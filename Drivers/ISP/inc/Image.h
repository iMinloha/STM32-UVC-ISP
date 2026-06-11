#ifndef ARMVISION_IMAGE_H
#define ARMVISION_IMAGE_H

#include <stdint.h>

// main之前的操作
#define priori_run(id) __attribute__((constructor(id)))
#define posterior_run(id) __attribute__((destructor(id)))

// 图像属性
typedef enum {
    BGR,
    RGB565,
    RGB888,
    GRAY,
} eImgAttribute;

// 4字节对齐的图像结构体
typedef struct {
    uint16_t width, height;
    eImgAttribute attribute;
    uint32_t* img_data;
} __attribute__((aligned(4)))
Image_t;

// 色彩转换模式
typedef enum {
    BGR2GRAY,
    BGR2RGB565,
    BGR2RGB888,
    RGB585_RGB888,
} eCVT_Mode;
void cvtColor(Image_t *src, Image_t *dst, eCVT_Mode mode);

// 显示图像
__attribute__((weak)) void imshow(char* title, const Image_t *src);

// 复制一份图像
void ImageClone(Image_t *src, Image_t *dst);

typedef enum {
    HE,         // 直方图均衡
    AHE,        // 自适应直方图均衡
    CLHE,       // 限制对比度的直方图均衡
    CLAHE,      // 限制对比度的自适应直方图均衡
} eHistogramEqualization;
void histogram(Image_t *src, Image_t *dst, eHistogramEqualization method);

#endif //ARMVISION_IMAGE_H