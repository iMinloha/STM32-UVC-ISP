/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    jpeg.c
  * @brief   STM32H7 硬件 JPEG 编码: RGB565(320x240) -> JPEG
  *
  *  ★ 关键认知: 硬件 JPEG 编码器只接受 YCbCr 的 MCU 块数据, 不能直接喂 RGB/ARGB。
  *    一次性的 HAL_JPEG_Encode() 不做颜色转换 —— 你喂 ARGB8888 进去, 那个每4字节
  *    一个的 alpha 固定字节会被当成 YCbCr 采样, 直接表现为"稳定竖条纹"。
  *    正确做法: 用 jpeg_utils 把 RGB565 -> YCbCr(MCU), 在回调式 _IT 编码里喂入。
  *
  *  ★ 不需要把 RGB565 扩成 ARGB8888 —— jpeg_utils_conf.h 已配 JPEG_RGB565,
  *    转换函数直接吃 RGB565。把 TestTask 里那步扩展删掉即可。
  ******************************************************************************
  */
/* USER CODE END Header */
#include "jpeg.h"
#include "jpeg_utils.h"
#include <string.h>

JPEG_HandleTypeDef hjpeg;

/* ---- 图像参数 (320x240, 4:2:0) ---- */
#define IMG_W          320
#define IMG_H          240
/* 4:2:0: 1 个 MCU = 16x16 像素
 *   输入(RGB565): 16*16*2 = 512 字节/MCU
 *   输出(YCbCr) : 6*64    = 384 字节/MCU  (= YCBCR_420_BLOCK_SIZE) */
#define MCU_IN_BYTES   (16 * 16 * 2)        /* 512: 转换函数 DataCount 按"输入字节"算 */
#define MCU_OUT_BYTES  (6 * 64)             /* 384 */
#define MCU_CHUNK      16                   /* 每次转换/喂入的 MCU 数 */

__attribute__((aligned(32)))
static uint8_t mcu_buf[MCU_CHUNK * MCU_OUT_BYTES];   /* YCbCr MCU 临时缓冲 */

/* ---- 单次编码状态 ---- */
static JPEG_RGBToYCbCr_Convert_Function pRGBToYCbCr;
static uint32_t          MCU_TotalNb;     /* 整帧 MCU 总数 */
static uint32_t          MCU_Index;       /* 已转换 MCU 数 */
static uint8_t          *rgb_in;          /* 源 RGB565 整帧基址 (转换函数用绝对偏移寻址) */
static uint8_t          *jpg_out;
static uint32_t          jpg_out_max;
static volatile uint32_t jpg_out_len;
static volatile uint8_t  enc_done;
static volatile uint8_t  enc_error;

void MX_JPEG_Init(void)
{
  hjpeg.Instance = JPEG;
  if (HAL_JPEG_Init(&hjpeg) != HAL_OK)
  {
    Error_Handler();
  }
  JPEG_InitColorTables();   /* 使用 jpeg_utils 前必须初始化一次颜色表 */
}

void HAL_JPEG_MspInit(JPEG_HandleTypeDef* jpegHandle)
{
  if (jpegHandle->Instance == JPEG)
  {
    __HAL_RCC_JPEG_CLK_ENABLE();
    /* ★ 回调式 _IT 编码必须使能 JPEG 中断, 否则编码永远不会完成(全黑) */
    HAL_NVIC_SetPriority(JPEG_IRQn, 6, 0);
    HAL_NVIC_EnableIRQ(JPEG_IRQn);
  }
}
void HAL_JPEG_MspDeInit(JPEG_HandleTypeDef* jpegHandle)
{
  if (jpegHandle->Instance == JPEG) __HAL_RCC_JPEG_CLK_DISABLE();
}

/* 把第 [MCU_Index, MCU_Index+nb) 批 MCU 从 RGB565 转成 YCbCr 写入 mcu_buf,
 * 返回这次实际转换的 MCU 数, conv_bytes 为产出的字节数。*/
static uint32_t convert_chunk(uint32_t *conv_bytes)
{
  uint32_t remaining = MCU_TotalNb - MCU_Index;
  uint32_t nb = (remaining > MCU_CHUNK) ? MCU_CHUNK : remaining;
  /* DataCount 按"输入字节数"传: 4:2:0 RGB565 每 MCU 512 字节 -> numberMCU = DataCount/512 */
  uint32_t done = pRGBToYCbCr(rgb_in, mcu_buf, MCU_Index, nb * MCU_IN_BYTES, conv_bytes);
  MCU_Index += done;
  return done;
}

/* HAL 索要更多输入: 转换下一批并喂进去 */
void HAL_JPEG_GetDataCallback(JPEG_HandleTypeDef *hj, uint32_t NbDecodedData)
{
  (void)NbDecodedData;
  if (MCU_Index < MCU_TotalNb)
  {
    uint32_t conv_bytes = 0;
    convert_chunk(&conv_bytes);
    HAL_JPEG_ConfigInputBuffer(hj, mcu_buf, conv_bytes);
  }
  else
  {
    HAL_JPEG_ConfigInputBuffer(hj, NULL, 0);
  }
}

/* HAL 产出 JPEG: 直接写进我们给的 jpg_out, 这里累计长度并补充剩余空间 */
void HAL_JPEG_DataReadyCallback(JPEG_HandleTypeDef *hj, uint8_t *pOut, uint32_t len)
{
  jpg_out_len = (uint32_t)(pOut - jpg_out) + len;
  if (jpg_out_max > jpg_out_len)
    HAL_JPEG_ConfigOutputBuffer(hj, jpg_out + jpg_out_len, jpg_out_max - jpg_out_len);
}

void HAL_JPEG_EncodeCpltCallback(JPEG_HandleTypeDef *hj) { (void)hj; enc_done = 1; }
void HAL_JPEG_ErrorCallback(JPEG_HandleTypeDef *hj)      { (void)hj; enc_error = 1; enc_done = 1; }

/* ----------------------------------------------------------------------------
 * 同步编码一帧 RGB565 -> JPEG, 返回真实字节数(0=失败)。
 * src_rgb565: 320x240 紧密打包的 RGB565 整帧基址(2字节/像素, 行距=640字节)。
 * 源若由 DMA 写入(本工程在 DCMI 帧回调里已 InvalidateDCache, 无需重复);
 * 若你在别处用 CPU 没经 cache 处理, 调用前自行 SCB_InvalidateDCache_by_Addr。
 * -------------------------------------------------------------------------- */
uint32_t HW_JPEG_Encode(uint8_t *src_rgb565, uint8_t *dst_jpeg, uint32_t dst_max)
{
  JPEG_ConfTypeDef conf = {0};
  conf.ImageWidth        = IMG_W;
  conf.ImageHeight       = IMG_H;
  conf.ChromaSubsampling = JPEG_420_SUBSAMPLING;
  conf.ColorSpace        = JPEG_YCBCR_COLORSPACE;
  conf.ImageQuality      = 75;

  if (HAL_JPEG_ConfigEncoding(&hjpeg, &conf) != HAL_OK) return 0;
  if (JPEG_GetEncodeColorConvertFunc(&conf, &pRGBToYCbCr, &MCU_TotalNb) != HAL_OK) return 0;

  rgb_in      = src_rgb565;
  jpg_out     = dst_jpeg;
  jpg_out_max = dst_max;
  jpg_out_len = 0;
  MCU_Index   = 0;
  enc_done    = 0;
  enc_error   = 0;

  /* 预转换首批 MCU 作为初始输入 */
  uint32_t first_bytes = 0;
  convert_chunk(&first_bytes);

  if (HAL_JPEG_Encode_IT(&hjpeg, mcu_buf, first_bytes, dst_jpeg, dst_max) != HAL_OK)
    return 0;

  /* 裸机自旋; FreeRTOS 建议在 Cplt/Error 回调里 xSemaphoreGiveFromISR, 这里等信号量。
   * 加超时兜底: 万一 JPEG 中断没配好, 也不至于整个任务死锁。*/
  uint32_t t0 = HAL_GetTick();
  while (!enc_done)
  {
    if ((HAL_GetTick() - t0) > 200u)   /* 200ms 还没完成 => 异常, 放弃本帧 */
    {
      HAL_JPEG_Abort(&hjpeg);
      return 0;
    }
  }
  if (enc_error) return 0;

  return jpg_out_len;   /* 精确长度, 无需扫 EOI */
}