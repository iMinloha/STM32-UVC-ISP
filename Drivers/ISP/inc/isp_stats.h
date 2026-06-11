/**
 * @file    isp_stats.h
 * @brief   Frame statistics computation for 3A algorithms
 *
 * @details Computes R/G/B channel sums, luminance histogram, and mean
 *          luminance from RGB565 frames using subsampled scanning for
 *          performance. Used by AE and AWB control loops.
 */

#ifndef ARMVISION_ISP_STATS_H
#define ARMVISION_ISP_STATS_H

#include <stdint.h>

/*===========================================================================
 * Frame Statistics Structure
 *===========================================================================*/

/**
 * @brief Statistics gathered from one frame for 3A algorithms.
 *
 * All sums use 8-bit expanded channel values (R8, G8, B8).
 * Histogram covers full 0-255 luminance range in 32 bins (8 levels/bin).
 */
typedef struct {
    uint32_t r_sum;         /**< Sum of R8 channel values over sampled pixels  */
    uint32_t g_sum;         /**< Sum of G8 channel values over sampled pixels  */
    uint32_t b_sum;         /**< Sum of B8 channel values over sampled pixels  */
    uint32_t pixel_count;   /**< Number of pixels actually sampled             */
    uint32_t hist_y[32];    /**< 32-bin luminance histogram (counts per bin)   */
    uint8_t  mean_y;        /**< Mean luminance Y (0-255)                      */
} ISP_FrameStats_t;

/*===========================================================================
 * Public API
 *===========================================================================*/

/**
 * @brief Compute frame statistics from an RGB565 buffer with subsampling.
 *
 * Scans every Nth pixel horizontally and every Nth row vertically
 * (N = subsample). With subsample=4 on 320x240, ~4800 pixels are sampled.
 *
 * @param frame      Pointer to RGB565 pixel buffer (uint16_t per pixel).
 * @param width      Image width in pixels.
 * @param height     Image height in pixels.
 * @param subsample  Pixel stride for sampling (1 = every pixel, 4 = every 4th).
 *                   Must be >= 1. Default: 4.
 * @param stats      Output statistics structure (zeroed and filled).
 */
void ISP_Stats_Compute(const uint16_t *frame,
                       uint16_t width, uint16_t height,
                       uint8_t subsample,
                       ISP_FrameStats_t *stats);

#endif /* ARMVISION_ISP_STATS_H */
