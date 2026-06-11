/**
 * @file    isp_ae.c
 * @brief   Auto Exposure control via SCCB writes to OV5640 registers
 *
 * @details Implements a PI (Proportional-Integral) controller that
 *          reads frame mean luminance and adjusts the OV5640 sensor's
 *          exposure time and analog gain via the SCCB bus.
 *
 *          Control strategy:
 *           1. Compare mean_y to target_luma
 *           2. If within hysteresis deadband: no change
 *           3. If too dark: increase exposure first, then gain
 *           4. If too bright: decrease gain first, then exposure
 *           5. Use group access (0x3212) for atomic register updates
 *
 *          OV5640 registers:
 *            0x3500-0x3502: AEC exposure (20-bit, lines)
 *            0x350A-0x350B: AEC gain (10-bit, 1/16 units)
 *            0x3212:        Group parameter access
 */

#include "isp_ae.h"
#include <stddef.h>
#include "sccb.h"

/*===========================================================================
 * OV5640 Register Addresses
 *===========================================================================*/

#define OV5640_REG_AEC_PK_EXPO_L    0x3500   /**< AEC exposure [7:0]       */
#define OV5640_REG_AEC_PK_EXPO_M    0x3501   /**< AEC exposure [15:8]      */
#define OV5640_REG_AEC_PK_EXPO_H    0x3502   /**< AEC exposure [19:16]     */
#define OV5640_REG_GAIN_H           0x350A   /**< Gain [9:8] (bits 1:0)    */
#define OV5640_REG_GAIN_L           0x350B   /**< Gain [7:0]               */
#define OV5640_REG_GROUP_ACCESS     0x3212   /**< Group param hold         */
#define OV5640_REG_AEC_CTRL         0x3A00   /**< AEC control register     */

/*===========================================================================
 * Module state
 *===========================================================================*/

static ISP_AE_Config_t ae_cfg;

/** Current exposure and gain values (read from hardware) */
static uint16_t current_exposure = 100;    /* Default ~100 lines */
static uint16_t current_gain     = 16;     /* Default 1.0x (16/16) */

/**
 * According to the OV5640 datasheet:
 *   Gain register format is 10-bit, with 1x = 16 (0x010).
 *   Exposure is in units of lines (row times).
 *   Combined value: current_exposure << 12 | current_gain
 */

/** Integral term for PI controller (anti-windup limited) */
static int32_t ae_integral = 0;

/*===========================================================================
 * Internal helpers
 *===========================================================================*/

/**
 * @brief Read current exposure value from OV5640 registers.
 *
 * @return 20-bit exposure value in lines.
 */
static uint32_t ae_read_exposure(void)
{
    uint8_t lo = SCCB_ReadReg_16Bit(OV5640_REG_AEC_PK_EXPO_L);
    uint8_t mi = SCCB_ReadReg_16Bit(OV5640_REG_AEC_PK_EXPO_M);
    uint8_t hi = SCCB_ReadReg_16Bit(OV5640_REG_AEC_PK_EXPO_H);
    return ((uint32_t)(hi & 0x0F) << 16) | ((uint32_t)mi << 8) | (uint32_t)lo;
}

/**
 * @brief Read current analog gain from OV5640 registers.
 *
 * @return 10-bit gain value in 1/16 units (16 = 1.0x).
 */
static uint16_t ae_read_gain(void)
{
    uint8_t hi = SCCB_ReadReg_16Bit(OV5640_REG_GAIN_H);   /* bits 1:0 */
    uint8_t lo = SCCB_ReadReg_16Bit(OV5640_REG_GAIN_L);   /* bits 7:0 */
    return ((uint16_t)(hi & 0x03) << 8) | (uint16_t)lo;
}

/**
 * @brief Write exposure and gain atomically using group access.
 *
 * Writes all registers within a group hold (0x03) / launch (0x13, 0xA3)
 * sequence so the sensor applies them on the same frame boundary.
 *
 * @param exposure  20-bit exposure value in lines.
 * @param gain      10-bit gain value in 1/16 units.
 */
static void ae_write_exposure_gain(uint32_t exposure, uint16_t gain)
{
    /* Begin group hold */
    SCCB_WriteReg_16Bit(OV5640_REG_GROUP_ACCESS, 0x03);

    /* Write exposure */
    SCCB_WriteReg_16Bit(OV5640_REG_AEC_PK_EXPO_L, (uint8_t)(exposure & 0xFF));
    SCCB_WriteReg_16Bit(OV5640_REG_AEC_PK_EXPO_M, (uint8_t)((exposure >> 8) & 0xFF));
    SCCB_WriteReg_16Bit(OV5640_REG_AEC_PK_EXPO_H, (uint8_t)((exposure >> 16) & 0x0F));

    /* Write gain */
    SCCB_WriteReg_16Bit(OV5640_REG_GAIN_H, (uint8_t)((gain >> 8) & 0x03));
    SCCB_WriteReg_16Bit(OV5640_REG_GAIN_L, (uint8_t)(gain & 0xFF));

    /* End group hold and launch */
    SCCB_WriteReg_16Bit(OV5640_REG_GROUP_ACCESS, 0x13);
    SCCB_WriteReg_16Bit(OV5640_REG_GROUP_ACCESS, 0xA3);
}

/**
 * @brief Clamp a value to [min, max] range.
 */
static inline int32_t clamp_i32(int32_t val, int32_t min, int32_t max)
{
    if (val < min) return min;
    if (val > max) return max;
    return val;
}

/*===========================================================================
 * Public API
 *===========================================================================*/

/**
 * @brief Initialize Auto Exposure controller.
 */
void ISP_AE_Init(const ISP_AE_Config_t *cfg)
{
    if (cfg != NULL) {
        ae_cfg = *cfg;
    } else {
        /* Safe defaults */
        ae_cfg.target_luma   = 128;
        ae_cfg.hysteresis    = 6;
        ae_cfg.exposure_step = 16;
        ae_cfg.gain_step     = 2;
        ae_cfg.exposure_min  = 4;
        ae_cfg.exposure_max  = 1200;
        ae_cfg.gain_min      = 16;
        ae_cfg.gain_max      = 256;
        ae_cfg.speed_select  = 1;
    }

    /* Read current exposure/gain from sensor as starting point */
    uint32_t exp = ae_read_exposure();
    uint16_t gain = ae_read_gain();

    if (exp > 0 && gain > 0) {
        current_exposure = (exp > ae_cfg.exposure_max) ? ae_cfg.exposure_max : (uint16_t)exp;
        current_gain     = (gain > ae_cfg.gain_max)     ? ae_cfg.gain_max     : gain;
    } else {
        /* Fallback defaults if register read fails */
        current_exposure = 100;
        current_gain     = 16;
    }

    ae_integral = 0;

    /* Disable OV5640 hardware AEC */
    uint8_t aec_ctrl = SCCB_ReadReg_16Bit(OV5640_REG_AEC_CTRL);
    aec_ctrl &= ~0x01;   /* Clear bit 0: disable auto AEC */
    SCCB_WriteReg_16Bit(OV5640_REG_AEC_CTRL, aec_ctrl);
}

/**
 * @brief Run one AE control loop iteration.
 *
 * @return 1 if registers were updated, 0 if no change.
 */
int ISP_AE_Update(const ISP_FrameStats_t *stats)
{
    if (stats == NULL || stats->pixel_count == 0) return 0;

    int32_t mean_y = (int32_t)stats->mean_y;
    int32_t target = (int32_t)ae_cfg.target_luma;
    int32_t error  = target - mean_y;

    /* Deadband: do nothing if within hysteresis */
    if (error >= -(int32_t)ae_cfg.hysteresis && error <= (int32_t)ae_cfg.hysteresis) {
        /* Decay integral term toward zero when in deadband */
        ae_integral = (ae_integral * 7) / 8;
        return 0;
    }

    /* PI controller constants (speed-dependent) */
    /* Kp: proportional gain; Ki: integral gain */
    int32_t Kp = (int32_t)ae_cfg.exposure_step << (2 - ae_cfg.speed_select);  /* More aggressive at higher speed */
    int32_t Ki = (int32_t)ae_cfg.gain_step;
    if (Kp < 1) Kp = 1;  /* Ensure minimum proportional action */

    /* Proportional term */
    int32_t adjustment = error * Kp / 32;

    /* Integral term with anti-windup */
    ae_integral += error * Ki;
    ae_integral = clamp_i32(ae_integral, -200, 200);

    /* Total adjustment */
    int32_t total_adj = adjustment + (ae_integral / 16);

    /* Compute new exposure and gain */
    int32_t new_exp = (int32_t)current_exposure;
    int32_t new_gain = (int32_t)current_gain;

    if (error > 0) {
        /* Too dark: increase exposure first, then gain */
        if (new_exp < (int32_t)ae_cfg.exposure_max) {
            new_exp += total_adj;
            if (new_exp > (int32_t)ae_cfg.exposure_max) {
                int32_t overflow = new_exp - (int32_t)ae_cfg.exposure_max;
                new_exp = (int32_t)ae_cfg.exposure_max;
                /* Apply overflow to gain */
                new_gain += overflow / 4;
            }
        } else {
            /* Exposure at max, increase gain */
            new_gain += total_adj / 4;
        }
    } else {
        /* Too bright: decrease gain first, then exposure */
        if (new_gain > (int32_t)ae_cfg.gain_min) {
            new_gain -= (-total_adj) / 4;
            if (new_gain < (int32_t)ae_cfg.gain_min) {
                int32_t overflow = (int32_t)ae_cfg.gain_min - new_gain;
                new_gain = (int32_t)ae_cfg.gain_min;
                new_exp -= overflow * 4;
            }
        } else {
            /* Gain at min, decrease exposure */
            new_exp -= (-total_adj);
        }
    }

    /* Clamp to limits */
    new_exp  = clamp_i32(new_exp,  (int32_t)ae_cfg.exposure_min, (int32_t)ae_cfg.exposure_max);
    new_gain = clamp_i32(new_gain, (int32_t)ae_cfg.gain_min,     (int32_t)ae_cfg.gain_max);

    /* Check if values changed */
    if (new_exp == (int32_t)current_exposure && new_gain == (int32_t)current_gain) {
        return 0;
    }

    /* Write new values to sensor */
    current_exposure = (uint16_t)new_exp;
    current_gain     = (uint16_t)new_gain;
    ae_write_exposure_gain((uint32_t)current_exposure, current_gain);

    return 1;
}

/**
 * @brief Get current exposure and gain state.
 */
void ISP_AE_GetState(uint16_t *exposure_lines, uint16_t *gain_16ths)
{
    if (exposure_lines != NULL) *exposure_lines = current_exposure;
    if (gain_16ths != NULL)    *gain_16ths     = current_gain;
}

/**
 * @brief Reset the AE controller.
 */
void ISP_AE_Reset(void)
{
    ae_integral = 0;

    /* Re-read current state from sensor */
    uint32_t exp = ae_read_exposure();
    uint16_t gain = ae_read_gain();

    if (exp > 0 && gain >= 16) {
        current_exposure = (uint16_t)exp;
        current_gain     = gain;
    }

    /* Re-disable hardware AEC */
    uint8_t aec_ctrl = SCCB_ReadReg_16Bit(OV5640_REG_AEC_CTRL);
    aec_ctrl &= ~0x01;
    SCCB_WriteReg_16Bit(OV5640_REG_AEC_CTRL, aec_ctrl);
}
