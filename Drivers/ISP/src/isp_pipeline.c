/**
 * @file    isp_pipeline.c
 * @brief   ISP Pipeline Orchestrator implementation
 *
 * @details Initializes all enabled ISP stages. By default, OV5640 hardware
 *          ISP blocks (AWB, CCM, AEC) remain ACTIVE — the factory-calibrated
 *          sensor processing is preserved. Software stages add an optional
 *          layer on top with safe identity defaults.
 *
 *          To switch to full software control, call
 *          ISP_Pipeline_OverrideHardware() after ISP_Pipeline_Init().
 *
 *          Hardware blocks that are NEVER disabled (sensor can't work without):
 *            - Gamma correction (0x5001 bit[0])
 *            - Lens shading / LENC (0x5000 bit[7])
 *            - Black pixel / white pixel correction (0x5000 bits[6:5])
 *            - Color interpolation / demosaicing (0x5000 bit[2])
 */

#include "isp_pipeline.h"
#include <stddef.h>
#include <string.h>
#include "sccb.h"

/*===========================================================================
 * OV5640 ISP control registers
 *===========================================================================*/

#define OV5640_REG_ISP_CTRL0    0x5000   /**< ISP control: LENC, BPC, WPC, CIP */
#define OV5640_REG_ISP_CTRL1    0x5001   /**< ISP control: SDE, scale, AWB, CCM, gamma */
#define OV5640_REG_AEC_CTRL     0x3A00   /**< AEC algorithm control */

/* 0x5001 bit definitions */
#define ISP_CTRL1_AWB_ENABLE    (1 << 2)  /**< Hardware AWB enable */
#define ISP_CTRL1_CCM_ENABLE    (1 << 1)  /**< Hardware CCM enable */

/* 0x3A00 bit definitions */
#define AEC_CTRL_AEC_ENABLE     (1 << 0)  /**< Hardware AEC algorithm enable */

/*===========================================================================
 * Module state
 *===========================================================================*/

/** Bitmask of currently enabled pipeline stages */
static uint32_t pipeline_stages = 0;

/** Frame counter for throttling 3A updates */
static uint32_t frame_counter = 0;

/** Internal statistics buffer (reused each frame) */
static ISP_FrameStats_t internal_stats;

/** Configurations for each stage */
static ISP_BLC_Config_t blc_config;
static ISP_AE_Config_t  ae_config;
static ISP_AWB_Config_t awb_config;
static ISP_CCM_Matrix_t ccm_matrix;

/** Flag: pipeline has been initialized */
static uint8_t pipeline_initialized = 0;

/*===========================================================================
 * Internal: OV5640 hardware ISP disable
 *===========================================================================*/

/**
 * @brief Disable OV5640 hardware blocks that are being replaced in software.
 *
 * Strategy: Read-modify-write the shared control registers to avoid
 * disturbing hardware blocks we want to keep active (gamma, LENC, etc.).
 */
static void pipeline_disable_hw_blocks(uint32_t stages)
{
    /* --- Disable hardware CCM --- */
    if (stages & ISP_STAGE_CCM) {
        uint8_t ctrl1 = SCCB_ReadReg_16Bit(OV5640_REG_ISP_CTRL1);
        ctrl1 &= ~ISP_CTRL1_CCM_ENABLE;   /* Clear bit 1 */
        SCCB_WriteReg_16Bit(OV5640_REG_ISP_CTRL1, ctrl1);
    }

    /* --- Disable hardware AWB --- */
    if (stages & ISP_STAGE_AWB) {
        uint8_t ctrl1 = SCCB_ReadReg_16Bit(OV5640_REG_ISP_CTRL1);
        ctrl1 &= ~ISP_CTRL1_AWB_ENABLE;   /* Clear bit 2 */
        SCCB_WriteReg_16Bit(OV5640_REG_ISP_CTRL1, ctrl1);
    }

    /* --- Disable hardware AEC --- */
    if (stages & ISP_STAGE_AE) {
        uint8_t aec_ctrl = SCCB_ReadReg_16Bit(OV5640_REG_AEC_CTRL);
        aec_ctrl &= ~AEC_CTRL_AEC_ENABLE;  /* Clear bit 0 */
        SCCB_WriteReg_16Bit(OV5640_REG_AEC_CTRL, aec_ctrl);
    }
}

/*===========================================================================
 * Public API
 *===========================================================================*/

/**
 * @brief Initialize the ISP pipeline.
 *
 * Does NOT modify OV5640 hardware registers — the sensor's internal
 * AWB, CCM, and AEC continue running normally. Software stages are
 * initialized with safe identity defaults.
 */
void ISP_Pipeline_Init(uint32_t enabled_stages,
                       const ISP_BLC_Config_t *blc_cfg,
                       const ISP_AE_Config_t *ae_cfg,
                       const ISP_AWB_Config_t *awb_cfg,
                       const ISP_CCM_Matrix_t *ccm)
{
    pipeline_stages = enabled_stages;
    frame_counter = 0;
    pipeline_initialized = 1;

    /* Store configurations (use defaults if NULL passed) */
    if (blc_cfg != NULL) {
        blc_config = *blc_cfg;
    } else {
        memset(&blc_config, 0, sizeof(blc_config));
    }

    if (ae_cfg != NULL) {
        ae_config = *ae_cfg;
    } else {
        /* Default AE config */
        ae_config.target_luma   = 128;
        ae_config.hysteresis    = 6;
        ae_config.exposure_step = 16;
        ae_config.gain_step     = 2;
        ae_config.exposure_min  = 4;
        ae_config.exposure_max  = 1200;
        ae_config.gain_min      = 16;
        ae_config.gain_max      = 256;
        ae_config.speed_select  = 1;
    }

    if (awb_cfg != NULL) {
        awb_config = *awb_cfg;
    } else {
        awb_config.r_gain_min   = 0x0800;
        awb_config.r_gain_max   = 0x3000;
        awb_config.b_gain_min   = 0x0800;
        awb_config.b_gain_max   = 0x3000;
        awb_config.sample_rate  = 4;
        awb_config.speed_select = 1;
    }

    if (ccm != NULL) {
        ccm_matrix = *ccm;
    } else {
        ccm_matrix = ISP_CCM_Identity;
    }

    /* NOTE: Hardware ISP blocks are NOT disabled here.
     * The OV5640's internal AWB, CCM, and AEC continue to operate.
     * Software stages are additive (safe identity defaults).
     * Call ISP_Pipeline_OverrideHardware() to switch to software control. */

    /* --- Initialize individual stages --- */
    if (enabled_stages & ISP_STAGE_BLC) {
        ISP_BLC_Init(&blc_config);
    }

    if (enabled_stages & ISP_STAGE_CCM) {
        ISP_CCM_Init(&ccm_matrix);
    }

    if (enabled_stages & ISP_STAGE_AE) {
        ISP_AE_Init(&ae_config);
    }

    if (enabled_stages & ISP_STAGE_AWB) {
        ISP_AWB_Init(&awb_config);
    }

    /* Clear initial stats */
    memset(&internal_stats, 0, sizeof(internal_stats));
}

/**
 * @brief [OPT-IN] Disable OV5640 hardware ISP blocks for software takeover.
 *
 * WARNING: After calling this, you are responsible for color accuracy.
 * Use ONLY with well-tuned software CCM and AWB parameters.
 */
void ISP_Pipeline_OverrideHardware(uint32_t stages)
{
    /* Only valid for stages that have software replacements */
    uint32_t valid_stages = stages & (ISP_STAGE_AE | ISP_STAGE_AWB | ISP_STAGE_CCM);
    if (valid_stages == 0) return;

    pipeline_disable_hw_blocks(valid_stages);
}

/**
 * @brief Process one frame through the enabled ISP pipeline stages.
 *
 * @return 1 if the buffer was modified (caller must SCB_CleanDCache),
 *         0 if all processing stages were no-ops (no clean needed).
 */
int ISP_Pipeline_Process(uint16_t *frame, uint16_t width, uint16_t height)
{
    int modified = 0;

    if (!pipeline_initialized || frame == NULL || width == 0 || height == 0) {
        return 0;
    }

    /* ====================================================================
     * Stage 1: Black Level Correction
     * ==================================================================== */
    if (pipeline_stages & ISP_STAGE_BLC) {
        if (ISP_BLC_Process(frame, width, height)) modified = 1;
    }

    /* ====================================================================
     * Stage 2: Auto White Balance — Gain Application
     * ==================================================================== */
    if (pipeline_stages & ISP_STAGE_AWB) {
        if (ISP_AWB_ApplyGains(frame, width, height)) modified = 1;
    }

    /* ====================================================================
     * Stage 3: Color Correction Matrix
     * ==================================================================== */
    if (pipeline_stages & ISP_STAGE_CCM) {
        if (ISP_CCM_Process(frame, width, height)) modified = 1;
    }

    /* ====================================================================
     * Stage 4: Frame Statistics (READ-ONLY — never modifies frame)
     * ==================================================================== */
    if ((pipeline_stages & ISP_STAGE_AE) || (pipeline_stages & ISP_STAGE_AWB)) {
        uint8_t subsample = awb_config.sample_rate;
        if (subsample == 0) subsample = 4;
        ISP_Stats_Compute(frame, width, height, subsample, &internal_stats);
    }

    /* ====================================================================
     * Stage 5: Auto Exposure — Control Loop (throttled, SCCB only)
     * ==================================================================== */
    if (pipeline_stages & ISP_STAGE_AE) {
        if ((frame_counter % ISP_AE_UPDATE_INTERVAL) == 0) {
            ISP_AE_Update(&internal_stats);
        }
    }

    /* ====================================================================
     * Stage 6: Auto White Balance — Control Loop (throttled, stats only)
     * ==================================================================== */
    if (pipeline_stages & ISP_STAGE_AWB) {
        if ((frame_counter % ISP_AWB_UPDATE_INTERVAL) == 0) {
            ISP_AWB_Update(&internal_stats);
        }
    }

    /* Increment frame counter (wraps safely) */
    frame_counter++;

    return modified;
}

/**
 * @brief Get the most recent frame statistics.
 */
const ISP_FrameStats_t* ISP_Pipeline_GetStats(void)
{
    if (!pipeline_initialized) return NULL;
    return &internal_stats;
}
