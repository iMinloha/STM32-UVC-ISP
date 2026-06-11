#include "Image.h"

#include "dcmi.h"
#include "dma2d.h"
#include "fmc.h"
#include "memctl.h"
#include "ov5640.h"

__attribute__((weak)) void imshow(char* title, const Image_t *src) {
    // LCD_CopyBuffer(0,0,Display_Width,Display_Height, (uint16_t *)Frame_Buffer);
    // LCD_DisplayString( 10 ,10, title);
}