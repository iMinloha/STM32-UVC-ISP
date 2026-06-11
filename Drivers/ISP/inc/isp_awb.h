/**
 * @file    isp_awb.h
 * @brief   Auto White Balance — Gray World algorithm with software gain apply
 *
 * @details Implements Auto White Balance using the Gray World assumption:
 *          the average of all colors in a scene should be gray (R=G=B).
 *
 *          Design decision: AWB gains are applied directly to the RGB565
 *          pixel buffer in software, rather than writing OV5640 AWB registers.
 *          This avoids the high latency of bit-banged SCCB writes and gives
 *          more deterministic control.
 *
 *          The control loop uses temporal IIR filtering for smooth,
 *          flicker-free transitions between lighting conditions.
 */

#ifndef ARMVISION_ISP_AWB_H
#define ARMVISION_ISP_AWB_H

#include "isp_config.h"
#include "isp_stats.h"

/*===========================================================================
 * Public API
 *===========================================================================*/

/**
 * @brief Initialize the Auto White Balance module.
 *
 * @param cfg  Pointer to AWB tuning configuration.
 */
void ISP_AWB_Init(const ISP_AWB_Config_t *cfg);

/**
 * @brief Run one iteration of the AWB control loop.
 *
 * Computes new R and B gains from frame statistics using Gray World,
 * applies temporal IIR filtering, and clamps to configured limits.
 *
 * Call periodically (every ~30 frames — ISP_AWB_UPDATE_INTERVAL).
 *
 * @param stats  Pointer to frame statistics from the most recent frame.
 * @return       1 if gains changed, 0 if unchanged.
 */
int ISP_AWB_Update(const ISP_FrameStats_t *stats);

/**
 * @brief Apply current AWB gains to an RGB565 frame in-place.
 *
 * Extracts each pixel to 8-bit R/G/B, multiplies by the current
 * filtered R and B gains in Q4.12, clamps, and repacks to RGB565.
 * G channel is unchanged (the reference for gray-world).
 *
 * Fast-path: if gains are within tolerance of unity (1.0x), returns 0
 * immediately — no pixel access, no cache clean needed.
 *
 * @param frame   Pointer to RGB565 pixel array (modified in-place).
 * @param width   Image width in pixels.
 * @param height  Image height in pixels.
 * @return        1 if frame was modified, 0 if fast-path skipped.
 */
int ISP_AWB_ApplyGains(uint16_t *frame, uint16_t width, uint16_t height);

/**
 * @brief Get the current filtered AWB gains.
 *
 * @param r_gain  Output: current R gain in Q4.12 format.
 * @param b_gain  Output: current B gain in Q4.12 format.
 */
void ISP_AWB_GetGains(q4_12_t *r_gain, q4_12_t *b_gain);

#endif /* ARMVISION_ISP_AWB_H */
