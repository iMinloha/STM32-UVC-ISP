/**
 * @file    isp_blc.h
 * @brief   Black Level Correction — subtracts per-channel offsets from RGB565
 *
 * @details Black level is the sensor's output when no light reaches the pixel.
 *          This module subtracts configurable per-channel offsets (R, G, B)
 *          from each RGB565 pixel to correct for residual black level after
 *          the sensor's internal optical black clamping.
 *
 *          Operates in-place on the frame buffer for zero-copy efficiency.
 */

#ifndef ARMVISION_ISP_BLC_H
#define ARMVISION_ISP_BLC_H

#include "isp_config.h"

/*===========================================================================
 * Public API
 *===========================================================================*/

/**
 * @brief Initialize the Black Level Correction module.
 *
 * @param cfg  Pointer to BLC configuration (channel offsets).
 *             Offsets are in native RGB565 bit-depth:
 *             R: 0-31 (5-bit), G: 0-63 (6-bit), B: 0-31 (5-bit).
 */
void ISP_BLC_Init(const ISP_BLC_Config_t *cfg);

/**
 * @brief Apply black level correction to an RGB565 frame in-place.
 *
 * For each pixel, extracts R(5-bit)/G(6-bit)/B(5-bit), subtracts the
 * configured per-channel offset, clamps to zero, and repacks to RGB565.
 *
 * Fast-path: if all offsets are zero, returns 0 immediately with no
 * memory access — no cache clean needed.
 *
 * @param frame   Pointer to RGB565 pixel array (modified in-place).
 * @param width   Image width in pixels.
 * @param height  Image height in pixels.
 * @return        1 if frame was modified, 0 if fast-path skipped.
 */
int ISP_BLC_Process(uint16_t *frame, uint16_t width, uint16_t height);

/**
 * @brief Update black level offsets at runtime.
 *
 * @param r_off  Red channel black level offset   (0..31).
 * @param g_off  Green channel black level offset (0..63).
 * @param b_off  Blue channel black level offset  (0..31).
 */
void ISP_BLC_SetOffsets(uint8_t r_off, uint8_t g_off, uint8_t b_off);

#endif /* ARMVISION_ISP_BLC_H */
