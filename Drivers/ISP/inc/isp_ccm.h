/**
 * @file    isp_ccm.h
 * @brief   Color Correction Matrix — 3x3 linear color transform
 *
 * @details Applies a 3x3 color correction matrix to each RGB565 pixel.
 *          The matrix operates in 8-bit expanded RGB space:
 *            [R_out]   [m[0][0] m[0][1] m[0][2]] [R_in]
 *            [G_out] = [m[1][0] m[1][1] m[1][2]] [G_in]
 *            [B_out]   [m[2][0] m[2][1] m[2][2]] [B_in]
 *
 *          Coefficients are in Q8.8 signed fixed-point (1.0 = 256).
 *          Results are clamped to [0, 255] and reduced back to
 *          native 5/6/5-bit RGB565.
 *
 *          Preset matrices are provided for common use cases.
 */

#ifndef ARMVISION_ISP_CCM_H
#define ARMVISION_ISP_CCM_H

#include "isp_config.h"

/*===========================================================================
 * Preset Matrix Declarations
 *===========================================================================*/

/** Identity matrix — passes colors through unchanged */
extern const ISP_CCM_Matrix_t ISP_CCM_Identity;

/**
 * OV5640 approximate default — moderate saturation enhancement.
 * Approximates the sensor's internal color matrix for similar rendering
 * when hardware CCM is disabled.
 */
extern const ISP_CCM_Matrix_t ISP_CCM_OV5640_Default;

/*===========================================================================
 * Public API
 *===========================================================================*/

/**
 * @brief Initialize the CCM module with a coefficient matrix.
 *
 * @param matrix  Pointer to a 3x3 Q8.8 matrix. Use preset constants
 *                (ISP_CCM_Identity, ISP_CCM_OV5640_Default) or a
 *                custom matrix.
 */
void ISP_CCM_Init(const ISP_CCM_Matrix_t *matrix);

/**
 * @brief Apply color correction matrix to an RGB565 frame in-place.
 *
 * Each pixel is expanded from 5/6/5-bit to 8-bit per channel, multiplied
 * by the 3x3 matrix, clamped, and reduced back to RGB565.
 *
 * Fast-path: if matrix is identity, returns 0 immediately — no pixel
 * access, no cache clean needed.
 *
 * @param frame   Pointer to RGB565 pixel array (modified in-place).
 * @param width   Image width in pixels.
 * @param height  Image height in pixels.
 * @return        1 if frame was modified, 0 if fast-path skipped.
 */
int ISP_CCM_Process(uint16_t *frame, uint16_t width, uint16_t height);

/**
 * @brief Load a new CCM matrix at runtime.
 *
 * Useful for switching matrices based on lighting conditions
 * (e.g., daylight vs tungsten presets).
 *
 * @param matrix  Pointer to new 3x3 Q8.8 matrix.
 */
void ISP_CCM_SetMatrix(const ISP_CCM_Matrix_t *matrix);

#endif /* ARMVISION_ISP_CCM_H */
