/**
 * @file    isp_config.h
 * @brief   Shared ISP types, fixed-point definitions, default configurations
 *
 * @details This header defines all common types and configuration structures
 *          used across the software ISP pipeline modules (BLC, AE, AWB, CCM).
 *          It uses fixed-point arithmetic throughout to avoid floating-point
 *          overhead on the STM32H750 Cortex-M7.
 */

#ifndef ARMVISION_ISP_CONFIG_H
#define ARMVISION_ISP_CONFIG_H

#include <stdint.h>

/*===========================================================================
 * Fixed-Point Format Definitions
 *===========================================================================*/

/** Q8.8 signed fixed-point: 8 integer + 8 fractional bits, 1.0 = 256 */
typedef int16_t q8_8_t;

/** Q4.12 unsigned fixed-point: 4 integer + 12 fractional bits, 1.0 = 4096 */
typedef uint16_t q4_12_t;

#define Q8_8_ONE    ((q8_8_t)256)    /**< 1.0 in Q8.8 */
#define Q4_12_ONE   ((q4_12_t)4096)  /**< 1.0 in Q4.12 */
#define Q8_8_MAX    ((q8_8_t)32767)  /**< Max positive Q8.8 value (~127.996) */
#define Q4_12_MAX   ((q4_12_t)65535) /**< Max Q4.12 value (~15.9998) */

/*===========================================================================
 * Pipeline Stage Enable Bitmask
 *===========================================================================*/

typedef enum {
    ISP_STAGE_BLC   = (1 << 0),  /**< Black Level Correction        */
    ISP_STAGE_CCM   = (1 << 1),  /**< Color Correction Matrix        */
    ISP_STAGE_AE    = (1 << 2),  /**< Auto Exposure (I2C control)    */
    ISP_STAGE_AWB   = (1 << 3),  /**< Auto White Balance             */
    ISP_STAGE_STATS = (1 << 4),  /**< Frame Statistics               */
    ISP_STAGE_ALL   = 0x1F       /**< All stages enabled             */
} ISP_Stage_t;

/*===========================================================================
 * Black Level Correction Configuration
 *===========================================================================*/

/**
 * @brief BLC per-channel offsets in native RGB565 bit-depth.
 *        R and B are 5-bit (0-31), G is 6-bit (0-63).
 *        Defaults are zero (pass-through).
 */
typedef struct {
    uint8_t r_offset;   /**< Red channel black level offset   (0..31) */
    uint8_t g_offset;   /**< Green channel black level offset (0..63) */
    uint8_t b_offset;   /**< Blue channel black level offset  (0..31) */
} ISP_BLC_Config_t;

/** Default BLC config — identity (no correction) */
#define ISP_BLC_CONFIG_DEFAULT  { 0, 0, 0 }

/*===========================================================================
 * Auto Exposure Configuration
 *===========================================================================*/

/**
 * @brief AE tuning parameters for the PI control loop.
 *
 * The AE controller compares mean frame luminance to target_luma and
 * adjusts OV5640 exposure time (preferred) and analog gain (secondary).
 */
typedef struct {
    uint8_t  target_luma;       /**< Target mean Y (0-255), default 128    */
    uint8_t  hysteresis;        /**< Deadband to prevent hunting, default 6 */
    uint8_t  exposure_step;     /**< Exposure change step, default 16       */
    uint8_t  gain_step;         /**< Gain change step (1/16 units), def 2   */
    uint16_t exposure_min;      /**< Min exposure lines, default 4          */
    uint16_t exposure_max;      /**< Max exposure lines, default 1200       */
    uint16_t gain_min;          /**< Min gain in 1/16 units, default 16     */
    uint16_t gain_max;          /**< Max gain in 1/16 units, default 256    */
    uint8_t  speed_select;      /**< 0=fast, 1=normal, 2=slow damping      */
} ISP_AE_Config_t;

/** Default AE config — balanced indoor/outdoor starting point */
#define ISP_AE_CONFIG_DEFAULT { \
    .target_luma   = 128,   \
    .hysteresis    = 6,     \
    .exposure_step = 16,    \
    .gain_step     = 2,     \
    .exposure_min  = 4,     \
    .exposure_max  = 1200,  \
    .gain_min      = 16,    \
    .gain_max      = 256,   \
    .speed_select  = 1      \
}

/*===========================================================================
 * Auto White Balance Configuration
 *===========================================================================*/

/**
 * @brief AWB tuning parameters using Gray World assumption.
 *
 * Gains are applied in software to the RGB565 pixel buffer.
 * Control loop updates gains every N frames with temporal IIR filtering.
 */
typedef struct {
    q4_12_t r_gain_min;     /**< Min R gain, default 0x0800 (0.5x)         */
    q4_12_t r_gain_max;     /**< Max R gain, default 0x3000 (3.0x)         */
    q4_12_t b_gain_min;     /**< Min B gain, default 0x0800 (0.5x)         */
    q4_12_t b_gain_max;     /**< Max B gain, default 0x3000 (3.0x)         */
    uint8_t sample_rate;    /**< Stats subsample factor, default 4          */
    uint8_t speed_select;   /**< IIR damping: 0=fast, 2=slow                */
} ISP_AWB_Config_t;

/** Default AWB config */
#define ISP_AWB_CONFIG_DEFAULT { \
    .r_gain_min   = 0x0800,  \
    .r_gain_max   = 0x3000,  \
    .b_gain_min   = 0x0800,  \
    .b_gain_max   = 0x3000,  \
    .sample_rate  = 4,       \
    .speed_select = 1        \
}

/*===========================================================================
 * Color Correction Matrix Configuration
 *===========================================================================*/

/**
 * @brief 3x3 Color Correction Matrix in Q8.8 signed fixed-point.
 *
 * Matrix layout:  m[row][col]
 *   row 0 = R output:  [R_coef, G_coef, B_coef]
 *   row 1 = G output:  [R_coef, G_coef, B_coef]
 *   row 2 = B output:  [R_coef, G_coef, B_coef]
 *
 * Identity matrix passes through unchanged.
 */
typedef struct {
    q8_8_t m[3][3];     /**< [output_channel][input_channel] coefficients  */
} ISP_CCM_Matrix_t;

/** Identity CCM — pass-through (1.0 on diagonal, 0.0 off-diagonal) */
#define ISP_CCM_IDENTITY { \
    .m = { \
        { Q8_8_ONE, 0,         0        }, \
        { 0,        Q8_8_ONE,  0        }, \
        { 0,        0,         Q8_8_ONE }  \
    } \
}

/**
 * @brief [EXPERIMENTAL] OV5640 saturation-boost CCM.
 *
 * WARNING: These coefficients are UNVERIFIED approximations. They produce
 * strong saturation enhancement that may cause clipping and distortion.
 * Use ISP_CCM_Identity for safe pass-through, or measure your own matrix
 * with a color chart for accurate results.
 *
 * To use: tune the coefficients for your specific sensor and lighting.
 * Typical well-tuned values have diagonal terms in [1.0, 1.8] (256-460 in Q8.8)
 * and off-diagonal terms in [-0.5, 0.1] (-128 to 26 in Q8.8).
 */
#define ISP_CCM_SATURATION_BOOST { \
    .m = { \
        {  358,  -51,  -51 },  /* R: 1.4*R - 0.2*G - 0.2*B */ \
        {  -36,  332,  -36 },  /* G: -0.14*R + 1.3*G - 0.14*B */ \
        {  -46,  -61,  358 }   /* B: -0.18*R - 0.24*G + 1.4*B */\
    } \
}

/* Backward-compat alias — use ISP_CCM_SATURATION_BOOST explicitly */
#define ISP_CCM_OV5640_DEFAULT ISP_CCM_SATURATION_BOOST

/*===========================================================================
 * 3A Throttle Intervals
 *===========================================================================*/

/** Number of frames between AE control loop updates (~1 Hz at 15 fps) */
#define ISP_AE_UPDATE_INTERVAL   15

/** Number of frames between AWB control loop updates (~0.5 Hz at 15 fps) */
#define ISP_AWB_UPDATE_INTERVAL  30

#endif /* ARMVISION_ISP_CONFIG_H */
