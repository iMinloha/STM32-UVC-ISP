#include "TestTask.h"
#include "ov5640.h"
#include "usbd_uvc_if.h"
#include "jpeg.h"
#include "isp_pipeline.h"

#define JPEG_SZ (64*1024)
static uint8_t jpg_buf0[JPEG_SZ] __attribute__((aligned(32)));
static uint8_t jpg_buf1[JPEG_SZ] __attribute__((aligned(32)));

void testTask(void const * argument) {
    static int buf_idx = 0;
    static int isp_initialized = 0;

    /* One-time ISP pipeline initialization.
     * By default, the OV5640's hardware AWB, CCM, and AEC remain ACTIVE.
     * Software stages (BLC, CCM, AWB) start with safe identity/pass-through
     * defaults so they add zero overhead when offsets/gains/matrix are unity.
     *
     * To switch to software-controlled 3A+CCM, uncomment the OverrideHardware
     * call below and tune the ISP_AE/AWB/CCM config parameters. */
    if (!isp_initialized) {
        ISP_BLC_Config_t blc_cfg = ISP_BLC_CONFIG_DEFAULT;   /* zero offsets */
        ISP_AE_Config_t  ae_cfg  = ISP_AE_CONFIG_DEFAULT;    /* safe defaults */
        ISP_AWB_Config_t awb_cfg = ISP_AWB_CONFIG_DEFAULT;   /* unity gains */
        ISP_CCM_Matrix_t ccm     = ISP_CCM_Identity;          /* pass-through */

        ISP_Pipeline_Init(
            ISP_STAGE_BLC | ISP_STAGE_CCM | ISP_STAGE_AE | ISP_STAGE_AWB | ISP_STAGE_STATS,
            &blc_cfg, &ae_cfg, &awb_cfg, &ccm
        );

        /* --- [OPT-IN] Uncomment to switch to full software ISP control ---
         * ISP_Pipeline_OverrideHardware(ISP_STAGE_AE | ISP_STAGE_AWB | ISP_STAGE_CCM);
         * WARNING: You MUST tune CCM, AWB gains, and AE targets first,
         * otherwise colors will be distorted and exposure may oscillate.
         */

        isp_initialized = 1;
    }

    OV5640_DMA_Transmit_Continuous(Camera_Buffer0, CAMERA_TRIPLE_WORDS);

    while (1) {
        if (OV5640_FrameState == 1) {
            uint8_t *src = (uint8_t *)(Camera_FillIndex == 0 ? Camera_Buffer0
                                     : (Camera_FillIndex == 1 ? Camera_Buffer1
                                     : Camera_Buffer2));

            /* ================================================================
             * ISP Pipeline — in-place processing on the captured RGB565 frame
             *   BLC → AWB Gain Apply → CCM → Stats(→3A throttled)
             *
             * Returns 1 only if the buffer was actually modified by at least
             * one stage. With default identity config, all stages fast-path
             * skip and return 0 — no cache maintenance needed.
             * ================================================================ */
            if (ISP_Pipeline_Process((uint16_t *)src, OV5640_Width, OV5640_Height)) {
                /* CPU modified the buffer: clean D-Cache so the JPEG HW
                 * encoder DMA sees updated pixel data. Aligned to 32 bytes
                 * as required by Cortex-M7 cache maintenance ops. */
                SCB_CleanDCache_by_Addr((uint32_t *)src, (CAMERA_FRAME_BYTES + 31) & ~31);
            }

            uint8_t *dst = (buf_idx == 0) ? jpg_buf0 : jpg_buf1;
            uint32_t jpg_sz = HW_JPEG_Encode(src, dst, JPEG_SZ);

            if (jpg_sz > 500 && jpg_sz < JPEG_SZ && dst[0]==0xFF && dst[1]==0xD8) {
                SCB_CleanDCache_by_Addr((uint32_t*)dst, (jpg_sz + 31) & ~31);
                jpeg_frame_ready(dst, jpg_sz);
                buf_idx ^= 1;  LED_TOGGLE;
            }
            OV5640_FrameState = 0;
        }
        osDelay(1);
    }
}
