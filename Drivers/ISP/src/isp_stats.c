/**
 * @file    isp_stats.c
 * @brief   Frame statistics computation implementation
 */

#include "isp_stats.h"
#include <stddef.h>
#include <string.h>

/* BT.601 luma coefficients scaled by 128 for integer computation:
 * Y = (R*38 + G*75 + B*15) / 128  (0.299R + 0.587G + 0.114B)
 * Shift-left LUT for 5/6-bit to 8-bit expansion with LSB dithering:
 *   R5→R8: val << 3 | val >> 2   (replicates top bits to LSBs)
 *   G6→G8: val << 2 | val >> 4
 *   B5→B8: val << 3 | val >> 2
 */

/** Expand 5-bit value to 8-bit by replicating upper bits */
static inline uint8_t expand5to8(uint8_t v) {
    return (uint8_t)((v << 3) | (v >> 2));
}

/** Expand 6-bit value to 8-bit by replicating upper bits */
static inline uint8_t expand6to8(uint8_t v) {
    return (uint8_t)((v << 2) | (v >> 4));
}

/** Fast luminance from 8-bit R,G,B using BT.601 integer weights */
static inline uint8_t luma_from_rgb8(uint8_t r, uint8_t g, uint8_t b) {
    /* 38 + 75 + 15 = 128, so result fits in uint8_t after shift */
    return (uint8_t)(((uint32_t)r * 38 + (uint32_t)g * 75 + (uint32_t)b * 15) >> 7);
}

/**
 * @brief Compute frame statistics from an RGB565 buffer with subsampling.
 */
void ISP_Stats_Compute(const uint16_t *frame,
                       uint16_t width, uint16_t height,
                       uint8_t subsample,
                       ISP_FrameStats_t *stats)
{
    uint32_t r_sum = 0;
    uint32_t g_sum = 0;
    uint32_t b_sum = 0;
    uint32_t hist[32];
    uint32_t pixel_count = 0;

    /* Validate parameters */
    if (frame == NULL || stats == NULL || width == 0 || height == 0) {
        if (stats != NULL) memset(stats, 0, sizeof(*stats));
        return;
    }

    if (subsample == 0) subsample = 1;

    /* Clear histogram */
    memset(hist, 0, sizeof(hist));

    /* Subsampled scan */
    for (uint16_t y = 0; y < height; y += subsample) {
        const uint16_t *row = frame + (uint32_t)y * width;

        for (uint16_t x = 0; x < width; x += subsample) {
            uint16_t p = row[x];

            /* Extract native channels */
            uint8_t r5 = (p >> 11) & 0x1F;
            uint8_t g6 = (p >> 5)  & 0x3F;
            uint8_t b5 =  p        & 0x1F;

            /* Expand to 8-bit */
            uint8_t r8 = expand5to8(r5);
            uint8_t g8 = expand6to8(g6);
            uint8_t b8 = expand5to8(b5);

            /* Accumulate channel sums (for AWB gray-world) */
            r_sum += r8;
            g_sum += g8;
            b_sum += b8;

            /* Luminance histogram */
            uint8_t y_luma = luma_from_rgb8(r8, g8, b8);
            hist[y_luma >> 3]++;   /* 32 bins, 8 levels each */

            pixel_count++;
        }
    }

    /* Store results */
    stats->r_sum = r_sum;
    stats->g_sum = g_sum;
    stats->b_sum = b_sum;
    stats->pixel_count = pixel_count;

    /* Copy histogram to uint8_t array (safe: max count per bin < 65536) */
    for (int i = 0; i < 32; i++) {
        /* Saturate to uint8_t for storage; in practice subsampled
         * counts won't exceed 255 per bin at 320x240 with subsample=4 */
        stats->hist_y[i] = (hist[i] > 255) ? 255 : (uint8_t)hist[i];
    }

    /* Compute mean luminance from histogram */
    if (pixel_count > 0) {
        uint32_t sum_y = 0;
        for (int i = 0; i < 32; i++) {
            /* Bin center = i * 8 + 4 */
            sum_y += hist[i] * (i * 8 + 4);
        }
        stats->mean_y = (uint8_t)(sum_y / pixel_count);
    } else {
        stats->mean_y = 0;
    }
}
