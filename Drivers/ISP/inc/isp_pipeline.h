/**
 * @file    isp_pipeline.h
 * @brief   ISP Pipeline Orchestrator — sequences all processing stages
 *
 * @details The pipeline orchestrator initializes all enabled ISP stages
 *          and processes each frame through the configured stages in order.
 *
 *          IMPORTANT: By default, the OV5640's hardware ISP (AWB, CCM, AEC)
 *          is LEFT ACTIVE. The sensor's factory-calibrated color processing
 *          is preserved. Software stages run as an ADDITIONAL layer on top.
 *
 *          To replace hardware ISP with software control, call
 *          ISP_Pipeline_OverrideHardware() AFTER ISP_Pipeline_Init().
 *          This is opt-in because the software parameters must be tuned
 *          for the specific sensor and lighting conditions.
 *
 *          Processing order per frame:
 *            1. BLC  — Black Level Correction (if enabled, default: zero offsets)
 *            2. AWB  — White Balance gain application (if enabled, default: unity)
 *            3. CCM  — Color Correction Matrix (if enabled, default: identity)
 *            4. STATS — Frame statistics (if AE or AWB enabled)
 *            5. AE   — Auto Exposure update (throttled, every N frames)
 *            6. AWB  — Auto White Balance update (throttled, every N frames)
 */

#ifndef ARMVISION_ISP_PIPELINE_H
#define ARMVISION_ISP_PIPELINE_H

#include "isp_config.h"
#include "isp_stats.h"
#include "isp_blc.h"
#include "isp_ae.h"
#include "isp_awb.h"
#include "isp_ccm.h"

/*===========================================================================
 * Public API
 *===========================================================================*/

/**
 * @brief Initialize the ISP pipeline.
 *
 * Initializes all enabled stages with their configurations.
 * OV5640 hardware ISP blocks are NOT modified — the sensor's internal
 * AWB, CCM, AEC, gamma, LENC, CIP all remain active.
 *
 * Software stages start with safe defaults (zero BLC offsets, identity CCM,
 * unity AWB gains, AE reads current hardware state).
 *
 * @param enabled_stages  Bitmask of ISP_Stage_t values to enable.
 * @param blc_cfg         BLC configuration (NULL = zero offsets).
 * @param ae_cfg          AE configuration (NULL = safe defaults).
 * @param awb_cfg         AWB configuration (NULL = unity gains).
 * @param ccm_matrix      CCM matrix (NULL = identity).
 */
void ISP_Pipeline_Init(uint32_t enabled_stages,
                       const ISP_BLC_Config_t *blc_cfg,
                       const ISP_AE_Config_t *ae_cfg,
                       const ISP_AWB_Config_t *awb_cfg,
                       const ISP_CCM_Matrix_t *ccm_matrix);

/**
 * @brief [OPT-IN] Disable OV5640 hardware ISP blocks and switch to software.
 *
 * After calling this, the sensor's internal AWB, CCM, and AEC are disabled.
 * The software pipeline stages take full control. Call this ONLY after
 * ISP_Pipeline_Init() and ONLY when you have properly tuned the software
 * parameters for your sensor and lighting conditions.
 *
 * WARNING: Without hardware ISP, the sensor outputs un-calibrated color.
 * You MUST have well-tuned software CCM and AWB to avoid distortion.
 *
 * Hardware gamma, LENC, CIP (demosaicing) are never disabled — the sensor
 * cannot function without them.
 *
 * @param stages  Bitmask of stages to override in software (AE, AWB, CCM).
 *                Only ISP_STAGE_AE, ISP_STAGE_AWB, ISP_STAGE_CCM are valid.
 */
void ISP_Pipeline_OverrideHardware(uint32_t stages);

/**
 * @brief Process one frame through all enabled ISP pipeline stages.
 *
 * This is the main entry point called from the capture task for each
 * new frame. Operates in-place on the frame buffer.
 *
 * The 3A stages (AE, AWB) are automatically throttled:
 *   - AE updates every ISP_AE_UPDATE_INTERVAL frames (~1 Hz)
 *   - AWB updates every ISP_AWB_UPDATE_INTERVAL frames (~0.5 Hz)
 *
 * @param frame   Pointer to RGB565 pixel array (modified in-place).
 * @param width   Image width in pixels.
 * @param height  Image height in pixels.
 * @return        1 if the frame buffer was modified (cache clean needed),
 *                0 if all stages were no-ops (cache clean NOT needed).
 */
int ISP_Pipeline_Process(uint16_t *frame, uint16_t width, uint16_t height);

/**
 * @brief Get the most recent frame statistics.
 *
 * Useful for debugging, logging, or external monitoring of the 3A state.
 *
 * @return Pointer to the internal frame statistics (read-only).
 */
const ISP_FrameStats_t* ISP_Pipeline_GetStats(void);

#endif /* ARMVISION_ISP_PIPELINE_H */
