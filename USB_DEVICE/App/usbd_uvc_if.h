#ifndef INC_USBD_CAMERA_H_
#define INC_USBD_CAMERA_H_

#include "main.h"
#include "usbd_uvc.h"

extern USBD_UVC_CameraTypeDef USBD_UVC_Camera;
void jpeg_frame_ready(uint8_t *buf, uint32_t len);

#endif
