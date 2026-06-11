/**
 * @file    isp_ae.h
 * @brief   Auto Exposure control via I2C (SCCB) to OV5640 sensor
 *
 * @details Implements a PI (Proportional-Integral) control loop that
 *          reads frame luminance statistics and adjusts the OV5640's
 *          exposure time and analog gain registers via the SCCB bus.
 *
 *          Control strategy:
 *            1. Prefer exposure adjustment (better SNR, less noise)
 *            2. Use analog gain only when exposure is at its limit
 *            3. Apply deadband hysteresis to prevent oscillation
 *            4. Use group access (0x3212) for atomic register updates
 *
 *          OV5640 Registers controlled:
 *            0x3500-0x3502  Exposure time (lines)
 *            0x350A-0x350B  Analog gain (1/16 units)
 *            0x3212         Group parameter access hold
 */

#ifndef ARMVISION_ISP_AE_H
#define ARMVISION_ISP_AE_H

#include "isp_config.h"
#include "isp_stats.h"

/*===========================================================================
 * Public API
 *===========================================================================*/

/**
 * @brief Initialize the Auto Exposure controller.
 *
 * Disables the OV5640's internal AEC algorithm and reads the current
 * exposure/gain values as the starting point.
 *
 * @param cfg  Pointer to AE tuning configuration.
 */
void ISP_AE_Init(const ISP_AE_Config_t *cfg);

/**
 * @brief Run one iteration of the AE control loop.
 *
 * Compares the frame mean luminance to the target and adjusts exposure/gain
 * via SCCB writes if outside the hysteresis deadband.
 *
 * Call periodically (every ~15 frames — ISP_AE_UPDATE_INTERVAL).
 *
 * @param stats  Pointer to frame statistics from the most recent frame.
 * @return       1 if registers were updated, 0 if no change was needed.
 */
int ISP_AE_Update(const ISP_FrameStats_t *stats);

/**
 * @brief Get the current exposure and gain state.
 *
 * @param exposure_lines  Output: current exposure time in lines.
 * @param gain_16ths      Output: current analog gain in 1/16 units.
 */
void ISP_AE_GetState(uint16_t *exposure_lines, uint16_t *gain_16ths);

/**
 * @brief Reset the AE controller to initial state.
 */
void ISP_AE_Reset(void);

#endif /* ARMVISION_ISP_AE_H */
