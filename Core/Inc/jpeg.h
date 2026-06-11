#ifndef __JPEG_H__
#define __JPEG_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "main.h"

extern JPEG_HandleTypeDef hjpeg;

void MX_JPEG_Init(void);
uint32_t HW_JPEG_Encode(uint8_t *src_rgb565, uint8_t *dst_jpeg, uint32_t dst_max);

#ifdef __cplusplus
}
#endif

#endif /* __JPEG_H__ */
