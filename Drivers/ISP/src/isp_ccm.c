/**
 * @file    isp_ccm.c
 * @brief   Color Correction Matrix implementation
 *
 * @details Applies a 3x3 color correction matrix in Q8.8 fixed-point
 *          to each RGB565 pixel. The pixel is expanded from 5/6/5-bit
 *          native to 8-bit per channel, multiplied by the matrix,
 *          clamped to [0, 255], and reduced back to RGB565.
 *
 *          Processing uses integer arithmetic throughout:
 *            R_out = clamp((m00*R + m01*G + m02*B + 128) >> 8, 0, 255)
 *            G_out = clamp((m10*R + m11*G + m12*B + 128) >> 8, 0, 255)
 *            B_out = clamp((m20*R + m21*G + m22*B + 128) >> 8, 0, 255)
 */

#include "isp_ccm.h"
#include <stddef.h>

/** Current color correction matrix in Q8.8 */
static ISP_CCM_Matrix_t ccm_matrix;

/*===========================================================================
 * Preset Matrices
 *===========================================================================*/

const ISP_CCM_Matrix_t ISP_CCM_Identity = ISP_CCM_IDENTITY;

const ISP_CCM_Matrix_t ISP_CCM_OV5640_Default = ISP_CCM_OV5640_DEFAULT;

/*===========================================================================
 * Internal helpers
 *===========================================================================*/

/** Expand 5-bit value to 8-bit with LSB dithering */
static inline uint8_t expand5to8(uint8_t v) {
    return (uint8_t)((v << 3) | (v >> 2));
}

/** Expand 6-bit value to 8-bit with LSB dithering */
static inline uint8_t expand6to8(uint8_t v) {
    return (uint8_t)((v << 2) | (v >> 4));
}

/** Reduce 8-bit (0-255) to 5-bit (0-31) with rounding and clamp */
static inline uint8_t reduce8to5(uint8_t v) {
    uint16_t r = (uint16_t)v + 4;
    r >>= 3;
    return (r > 31) ? 31 : (uint8_t)r;
}

/** Reduce 8-bit (0-255) to 6-bit (0-63) with rounding and clamp */
static inline uint8_t reduce8to6(uint8_t v) {
    uint16_t r = (uint16_t)v + 2;
    r >>= 2;
    return (r > 63) ? 63 : (uint8_t)r;
}

/**
 * @brief Apply CCM to a single RGB565 pixel.
 */
static inline uint16_t ccm_correct_pixel(uint16_t p, const ISP_CCM_Matrix_t *m)
{
    /* Extract and expand native channels to 8-bit */
    uint8_t r5 = (p >> 11) & 0x1F;
    uint8_t g6 = (p >> 5)  & 0x3F;
    uint8_t b5 =  p        & 0x1F;

    int32_t r8 = (int32_t)expand5to8(r5);
    int32_t g8 = (int32_t)expand6to8(g6);
    int32_t b8 = (int32_t)expand5to8(b5);

    /* Apply 3x3 matrix in Q8.8 fixed-point */
    int32_t r_out = ((int32_t)m->m[0][0] * r8 + (int32_t)m->m[0][1] * g8 + (int32_t)m->m[0][2] * b8 + 128) >> 8;
    int32_t g_out = ((int32_t)m->m[1][0] * r8 + (int32_t)m->m[1][1] * g8 + (int32_t)m->m[1][2] * b8 + 128) >> 8;
    int32_t b_out = ((int32_t)m->m[2][0] * r8 + (int32_t)m->m[2][1] * g8 + (int32_t)m->m[2][2] * b8 + 128) >> 8;

    /* Clamp to [0, 255] */
    if (r_out < 0) r_out = 0; else if (r_out > 255) r_out = 255;
    if (g_out < 0) g_out = 0; else if (g_out > 255) g_out = 255;
    if (b_out < 0) b_out = 0; else if (b_out > 255) b_out = 255;

    /* Reduce to native bit depth and repack */
    uint8_t r5o = reduce8to5((uint8_t)r_out);
    uint8_t g6o = reduce8to6((uint8_t)g_out);
    uint8_t b5o = reduce8to5((uint8_t)b_out);

    return (uint16_t)(((uint16_t)r5o << 11) | ((uint16_t)g6o << 5) | (uint16_t)b5o);
}

/*===========================================================================
 * Public API
 *===========================================================================*/

/**
 * @brief Initialize the CCM module.
 */
void ISP_CCM_Init(const ISP_CCM_Matrix_t *matrix)
{
    if (matrix != NULL) {
        ccm_matrix = *matrix;
    } else {
        ccm_matrix = ISP_CCM_Identity;
    }
}

/**
 * @brief Apply CCM to an RGB565 frame in-place.
 *
 * Checks for identity matrix as a fast-path short-circuit.
 *
 * @return 1 if frame was modified, 0 if fast-path skipped (identity matrix).
 */
int ISP_CCM_Process(uint16_t *frame, uint16_t width, uint16_t height)
{
    if (frame == NULL || width == 0 || height == 0) return 0;

    /* Fast path: identity matrix — no change needed */
    if (ccm_matrix.m[0][0] == Q8_8_ONE && ccm_matrix.m[0][1] == 0 && ccm_matrix.m[0][2] == 0 &&
        ccm_matrix.m[1][0] == 0        && ccm_matrix.m[1][1] == Q8_8_ONE && ccm_matrix.m[1][2] == 0 &&
        ccm_matrix.m[2][0] == 0        && ccm_matrix.m[2][1] == 0        && ccm_matrix.m[2][2] == Q8_8_ONE)
    {
        return 0;
    }

    uint32_t total_pixels = (uint32_t)width * height;

    for (uint32_t i = 0; i < total_pixels; i++) {
        frame[i] = ccm_correct_pixel(frame[i], &ccm_matrix);
    }

    return 1;
}

/**
 * @brief Load a new CCM matrix at runtime.
 */
void ISP_CCM_SetMatrix(const ISP_CCM_Matrix_t *matrix)
{
    if (matrix != NULL) {
        ccm_matrix = *matrix;
    }
}
