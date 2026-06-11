/**
 * @file    isp_awb.c
 * @brief   Auto White Balance — Gray World algorithm implementation
 *
 * @details Implements AWB with two components:
 *          1. Control loop: Uses frame stats (R/G/B sums) to compute
 *             new R and B gains via Gray World assumption. Applies
 *             temporal IIR filtering for stability.
 *          2. Gain application: Per-pixel software multiplication of
 *             R and B channels using Q4.12 gains. G channel is the
 *             reference (unchanged).
 *
 *          Why software gain apply instead of OV5640 registers:
 *          - SCCB bit-banged I2C is slow (~200kHz effective)
 *          - Register format is opaque/non-trivial
 *          - Per-pixel multiplication is fast on Cortex-M7
 *          - Full software control over gain range and transitions
 */

#include "isp_awb.h"
#include <stddef.h>
#include <string.h>

/*===========================================================================
 * Module state
 *===========================================================================*/

static ISP_AWB_Config_t awb_cfg;

/** Current filtered R and B gains in Q4.12 format */
static q4_12_t awb_r_gain = Q4_12_ONE;   /* Start at unity (1.0x) */
static q4_12_t awb_b_gain = Q4_12_ONE;

/** IIR filter shift for temporal smoothing */
static uint8_t awb_iir_alpha;   /* Pre-computed from speed_select */

/** Fast-start: first N updates use higher alpha for quick convergence */
static uint8_t awb_fast_start_count = 0;
#define AWB_FAST_START_UPDATES  3   /* First 3 updates use fast alpha */
#define AWB_FAST_ALPHA          192 /* 75% new, 25% old — rapid lock */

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
 * @brief Clamp a Q4.12 value to the specified min/max range.
 */
static inline q4_12_t clamp_gain(q4_12_t val, q4_12_t min, q4_12_t max)
{
    if (val < min) return min;
    if (val > max) return max;
    return val;
}

/**
 * @brief Apply AWB gains to a single RGB565 pixel.
 *
 * Expands to 8-bit, applies R and B gains (G unchanged), clamps, repacks.
 */
static inline uint16_t awb_apply_pixel(uint16_t p, q4_12_t r_gain, q4_12_t b_gain)
{
    /* Extract native channels */
    uint8_t r5 = (p >> 11) & 0x1F;
    uint8_t g6 = (p >> 5)  & 0x3F;
    uint8_t b5 =  p        & 0x1F;

    /* Expand to 8-bit */
    uint8_t r8 = expand5to8(r5);
    uint8_t g8 = expand6to8(g6);
    uint8_t b8 = expand5to8(b5);

    /* Apply gains in Q4.12 (multiply then shift right by 12) */
    uint16_t r_corr = (uint16_t)(((uint32_t)r8 * r_gain + 2048) >> 12);  /* +2048 = rounding */
    uint16_t b_corr = (uint16_t)(((uint32_t)b8 * b_gain + 2048) >> 12);

    /* Clamp to 8-bit range */
    if (r_corr > 255) r_corr = 255;
    if (b_corr > 255) b_corr = 255;

    /* G channel is unchanged (gray-world reference) — already 0-255 */

    /* Reduce to native bit depth and repack */
    uint8_t r5o = reduce8to5((uint8_t)r_corr);
    uint8_t g6o = reduce8to6(g8);
    uint8_t b5o = reduce8to5((uint8_t)b_corr);

    return (uint16_t)(((uint16_t)r5o << 11) | ((uint16_t)g6o << 5) | (uint16_t)b5o);
}

/*===========================================================================
 * Public API
 *===========================================================================*/

/**
 * @brief Initialize the AWB module.
 */
void ISP_AWB_Init(const ISP_AWB_Config_t *cfg)
{
    if (cfg != NULL) {
        awb_cfg = *cfg;
    } else {
        /* Safe defaults */
        memset(&awb_cfg, 0, sizeof(awb_cfg));
        awb_cfg.r_gain_min = 0x0800;
        awb_cfg.r_gain_max = 0x3000;
        awb_cfg.b_gain_min = 0x0800;
        awb_cfg.b_gain_max = 0x3000;
        awb_cfg.sample_rate = 4;
        awb_cfg.speed_select = 1;
    }

    /* Pre-compute IIR alpha from speed_select (0=fast, 2=slow) */
    /* alpha values: fast=64, normal=32, slow=16 (out of 256) */
    awb_iir_alpha = 64 >> awb_cfg.speed_select;
    if (awb_iir_alpha == 0) awb_iir_alpha = 16;

    awb_r_gain = Q4_12_ONE;
    awb_b_gain = Q4_12_ONE;
    awb_fast_start_count = 0;   /* Reset fast-start on init */
}

/**
 * @brief Run one AWB control loop iteration.
 *
 * Gray World: R_gain = G_mean / R_mean, B_gain = G_mean / B_mean.
 * Applies temporal IIR filter for smooth transitions.
 *
 * @return 1 if gains changed, 0 if unchanged or stats invalid.
 */
int ISP_AWB_Update(const ISP_FrameStats_t *stats)
{
    if (stats == NULL || stats->pixel_count == 0) return 0;

    /* Prevent division by zero on completely dark frames */
    if (stats->r_sum == 0 || stats->b_sum == 0 || stats->g_sum == 0) return 0;

    /* Compute per-channel means */
    uint32_t r_mean = stats->r_sum / stats->pixel_count;
    uint32_t g_mean = stats->g_sum / stats->pixel_count;
    uint32_t b_mean = stats->b_sum / stats->pixel_count;

    if (r_mean == 0 || b_mean == 0) return 0;

    /* Gray World: compute raw gains in Q4.12 */
    /* R_gain = G_mean / R_mean */
    q4_12_t r_gain_raw = (q4_12_t)((g_mean * Q4_12_ONE) / r_mean);
    /* B_gain = G_mean / B_mean */
    q4_12_t b_gain_raw = (q4_12_t)((g_mean * Q4_12_ONE) / b_mean);

    /* Clamp raw gains */
    r_gain_raw = clamp_gain(r_gain_raw, awb_cfg.r_gain_min, awb_cfg.r_gain_max);
    b_gain_raw = clamp_gain(b_gain_raw, awb_cfg.b_gain_min, awb_cfg.b_gain_max);

    /* Apply IIR temporal filter with fast-start:
     * First AWB_FAST_START_UPDATES use high alpha (75% new) for rapid lock.
     * After that, use the configured alpha for smooth, flicker-free tracking.
     *
     *   gain_filtered = (gain_raw * alpha + gain_old * (256 - alpha)) / 256
     */
    uint16_t alpha = (awb_fast_start_count < AWB_FAST_START_UPDATES)
                     ? AWB_FAST_ALPHA
                     : (uint16_t)awb_iir_alpha;

    q4_12_t r_new = (q4_12_t)(((uint32_t)r_gain_raw * alpha +
                               (uint32_t)awb_r_gain * (256 - alpha)) >> 8);
    q4_12_t b_new = (q4_12_t)(((uint32_t)b_gain_raw * alpha +
                               (uint32_t)awb_b_gain * (256 - alpha)) >> 8);

    awb_fast_start_count++;

    /* Check if gains changed significantly (more than 1 LSB in Q4.12) */
    int changed = 0;
    if (r_new != awb_r_gain || b_new != awb_b_gain) {
        awb_r_gain = r_new;
        awb_b_gain = b_new;
        changed = 1;
    }

    return changed;
}

/**
 * @brief Apply current AWB gains to an RGB565 frame in-place.
 */
/** Tolerance band around Q4_12_ONE (4096): gains in [4086, 4106]
 *  are treated as unity. Prevents round-trip quantization damage
 *  when AWB_Update produces gains trivially close to 1.0x. */
#define AWB_UNITY_TOLERANCE  10

int ISP_AWB_ApplyGains(uint16_t *frame, uint16_t width, uint16_t height)
{
    if (frame == NULL || width == 0 || height == 0) return 0;

    /* Fast path: gains within tolerance band of unity — skip */
    int16_t r_diff = (int16_t)awb_r_gain - (int16_t)Q4_12_ONE;
    int16_t b_diff = (int16_t)awb_b_gain - (int16_t)Q4_12_ONE;
    if (r_diff >= -AWB_UNITY_TOLERANCE && r_diff <= AWB_UNITY_TOLERANCE &&
        b_diff >= -AWB_UNITY_TOLERANCE && b_diff <= AWB_UNITY_TOLERANCE) {
        return 0;
    }

    uint32_t total_pixels = (uint32_t)width * height;

    for (uint32_t i = 0; i < total_pixels; i++) {
        frame[i] = awb_apply_pixel(frame[i], awb_r_gain, awb_b_gain);
    }

    return 1;
}

/**
 * @brief Get current filtered AWB gains.
 */
void ISP_AWB_GetGains(q4_12_t *r_gain, q4_12_t *b_gain)
{
    if (r_gain != NULL) *r_gain = awb_r_gain;
    if (b_gain != NULL) *b_gain = awb_b_gain;
}
