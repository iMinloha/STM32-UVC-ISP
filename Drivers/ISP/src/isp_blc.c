/**
 * @file    isp_blc.c
 * @brief   Black Level Correction implementation
 *
 * @details Processes two pixels at a time using 32-bit word access
 *          for efficiency. Extracts R5/G6/B5 from each RGB565 pixel,
 *          subtracts per-channel black level offsets, clamps to zero,
 *          and repacks.
 */

#include "isp_blc.h"
#include <stddef.h>

/* Per-channel black level offsets (native bit-depth) */
static uint8_t blc_r_offset = 0;   /* 5-bit: 0..31 */
static uint8_t blc_g_offset = 0;   /* 6-bit: 0..63 */
static uint8_t blc_b_offset = 0;   /* 5-bit: 0..31 */

/**
 * @brief Correct a single RGB565 pixel by subtracting black level offsets.
 */
static inline uint16_t blc_correct_pixel(uint16_t p)
{
    /* Extract native channels */
    int r5 = (p >> 11) & 0x1F;
    int g6 = (p >> 5)  & 0x3F;
    int b5 =  p        & 0x1F;

    /* Subtract black level offsets, clamp to zero */
    r5 -= blc_r_offset;
    if (r5 < 0) r5 = 0;

    g6 -= blc_g_offset;
    if (g6 < 0) g6 = 0;

    b5 -= blc_b_offset;
    if (b5 < 0) b5 = 0;

    /* Repack */
    return (uint16_t)(((uint16_t)r5 << 11) | ((uint16_t)g6 << 5) | (uint16_t)b5);
}

/**
 * @brief Initialize BLC with per-channel offsets.
 */
void ISP_BLC_Init(const ISP_BLC_Config_t *cfg)
{
    if (cfg != NULL) {
        blc_r_offset = cfg->r_offset;
        blc_g_offset = cfg->g_offset;
        blc_b_offset = cfg->b_offset;
    } else {
        blc_r_offset = 0;
        blc_g_offset = 0;
        blc_b_offset = 0;
    }
}

/**
 * @brief Apply BLC to an RGB565 frame in-place.
 *
 * Processes two pixels per iteration via 32-bit access for efficiency.
 *
 * @return 1 if frame was modified, 0 if fast-path skipped (all offsets zero).
 */
int ISP_BLC_Process(uint16_t *frame, uint16_t width, uint16_t height)
{
    if (frame == NULL || width == 0 || height == 0) return 0;

    /* Fast path: if all offsets are zero, skip processing */
    if (blc_r_offset == 0 && blc_g_offset == 0 && blc_b_offset == 0) return 0;

    uint32_t total_pixels = (uint32_t)width * height;
    uint32_t pair_count = total_pixels / 2;
    uint32_t *pair_ptr = (uint32_t *)frame;

    /* Process two pixels at a time via 32-bit word access */
    for (uint32_t i = 0; i < pair_count; i++) {
        uint32_t pair = pair_ptr[i];
        uint16_t p0 = (uint16_t)(pair & 0xFFFF);
        uint16_t p1 = (uint16_t)(pair >> 16);

        p0 = blc_correct_pixel(p0);
        p1 = blc_correct_pixel(p1);

        pair_ptr[i] = ((uint32_t)p1 << 16) | (uint32_t)p0;
    }

    /* Handle the last pixel if total count is odd */
    if (total_pixels & 1) {
        uint32_t last_idx = total_pixels - 1;
        frame[last_idx] = blc_correct_pixel(frame[last_idx]);
    }

    return 1;
}

/**
 * @brief Runtime update of black level offsets.
 */
void ISP_BLC_SetOffsets(uint8_t r_off, uint8_t g_off, uint8_t b_off)
{
    blc_r_offset = r_off;
    blc_g_offset = g_off;
    blc_b_offset = b_off;
}
