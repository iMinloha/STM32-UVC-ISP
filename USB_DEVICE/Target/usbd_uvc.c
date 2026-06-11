/* MJPEG UVC descriptor based on STM32_UVC reference, adapted for H7/320×240 */
#include "usbd_uvc.h"

uint8_t USBD_UVC_Init(USBD_HandleTypeDef *pdev, uint8_t cfgidx);
uint8_t USBD_UVC_DeInit(USBD_HandleTypeDef *pdev, uint8_t cfgidx);
uint8_t USBD_UVC_Setup(USBD_HandleTypeDef *pdev, USBD_SetupReqTypedef *req);
uint8_t USBD_UVC_EP0_RxReady(USBD_HandleTypeDef *pdev);
uint8_t USBD_UVC_DataIn(USBD_HandleTypeDef *pdev, uint8_t epnum);
uint8_t USBD_UVC_DataOut(USBD_HandleTypeDef *pdev, uint8_t epnum);
uint8_t USBD_UVC_SOF(USBD_HandleTypeDef *pdev);
uint8_t *USBD_UVC_GetFSCfgDesc(uint16_t *length);
uint8_t *USBD_UVC_GetHSCfgDesc(uint16_t *length);
uint8_t *USBD_UVC_GetUsrStrDescriptor(USBD_HandleTypeDef *pdev, uint8_t index, uint16_t *length);
void UVC_Req_GetCurrent(USBD_HandleTypeDef *pdev, USBD_SetupReqTypedef *req);
void UVC_Req_SetCurrent(USBD_HandleTypeDef *pdev, USBD_SetupReqTypedef *req);
__ALIGN_BEGIN uint8_t USBD_UVC_StrDesc[USBD_MAX_STR_DESC_SIZ] __ALIGN_END;

USBD_ClassTypeDef USBD_UVC = {
    USBD_UVC_Init, USBD_UVC_DeInit, USBD_UVC_Setup,
    NULL, USBD_UVC_EP0_RxReady,
    USBD_UVC_DataIn, USBD_UVC_DataOut, USBD_UVC_SOF,
    NULL, NULL,
    USBD_UVC_GetHSCfgDesc, USBD_UVC_GetFSCfgDesc, NULL, NULL
};

#define UVC_DESC_SZ 159
static uint8_t CfgDesc[UVC_DESC_SZ] = {
    /* Config */                      9,0x02, LOBYTE(UVC_DESC_SZ),HIBYTE(UVC_DESC_SZ), 2,1,0x11, 0x80,0xFA,
    /* IAD */                         8,0x0B, 0,2, 0x0E,0x03,0, 5,
    /* VC If(0) */                    9,0x04, 0,0,0, 0x0E,0x01,0, 5,
    /* VC Header */                   0x0D,0x24,0x01, 0x10,0x01, 0x27,0x00, 0x80,0x8D,0x5B,0x00, 1,1,
    /* Camera Terminal */             0x11,0x24,0x02, 1, 0x01,0x02, 0,0, 0,0,0,0,0,0, 2,0,0,
    /* Output Terminal */             9,0x24,0x03, 2, 0x01,0x01, 0,1, 0,
    /* VS If(0) */                    9,0x04, 1,0,0, 0x0E,0x02,0, 5,
    /* VS Header */                   0x0E,0x24,0x01, 1, 0x45,0x00, 0x81, 0,2, 0,0,0, 1,0,
    /* MJPEG Format (11B) */          0x0B,0x24,0x06, 1,1, 0x00, 1, 0,0, 0,0,
    /* MJPEG Frame 320×240 (38B) */   0x26,0x24,0x07, 1, 2,
                                      WBVAL(320),WBVAL(240),                     /* wWidth,wHeight */
                                      0x00,0x00,0x4B,0x00,                       /* dwMinBitRate */
                                      0x00,0x00,0x4B,0x00,                       /* dwMaxBitRate */
                                      0x00,0x00,0x01,0x00,                       /* dwMaxVideoFrameBufSize=64KB */
                                      DBVAL(UVC_VIDEO_INTERVAL),                  /* dwDefaultFrameInterval */
                                      0,                                          /* bFrameIntervalType=continuous */
                                      DBVAL(UVC_VIDEO_INTERVAL),                  /* dwMinFrameInterval */
                                      DBVAL(UVC_VIDEO_INTERVAL),                  /* dwMaxFrameInterval */
                                      0,0,0,0,                                    /* dwFrameIntervalStep */
    /* Color Matching */              6,0x24,0x0D, 1,1,4,
    /* VS If(1)-streaming */          9,0x04, 1,1,1, 0x0E,0x02,0, 5,
    /* Endpoint ISO IN */             7,5, 0x81, 0x05, WBVAL(UVC_IN_EP1_PACKET_SIZE), 1
};

/* Probe/Commit: UVC 1.5, 34 bytes */
static uint8_t ProbeCommit[34] = {
    0,0, 1,1,
    DBVAL(UVC_VIDEO_INTERVAL),                       /* dwFrameInterval */
    0,0, 0,0, 0,0, 0,0, 0,0,                         /* key, P, quality, window, delay */
    0x00,0x00,0x01,0x00,                              /* dwMaxVideoFrameSize=64KB */
    0,0,0,0, 0,0,0,0,                                  /* payload, clock */
    0, 0,0,0                                            /* framing, versions */
};

uint8_t USBD_UVC_RegisterCamera(USBD_HandleTypeDef *pdev, USBD_UVC_CameraTypeDef *camera)
{ if(camera) pdev->pUserData[pdev->classId]=camera; return 0; }

uint8_t USBD_UVC_Init(USBD_HandleTypeDef *pdev, uint8_t cfgidx)
{
  USBD_LL_OpenEP(pdev, 0x81, USBD_EP_TYPE_ISOC, UVC_IN_EP1_PACKET_SIZE);
  pdev->pClassData = USBD_malloc(sizeof(USBD_UVC_HandleTypeDef));
  if(!pdev->pClassData) return USBD_FAIL;
  USBD_UVC_HandleTypeDef *h = (USBD_UVC_HandleTypeDef *)pdev->pClassData;
  memset(h, 0, sizeof(*h));
  return USBD_OK;
}

uint8_t USBD_UVC_DeInit(USBD_HandleTypeDef *pdev, uint8_t cfgidx)
{ USBD_LL_CloseEP(pdev,0x81); if(pdev->pClassData){USBD_free(pdev->pClassData);pdev->pClassData=NULL;} return USBD_OK; }

USBD_UVC_HandleTypeDef *huvc;
uint8_t USBD_UVC_Setup(USBD_HandleTypeDef *pdev, USBD_SetupReqTypedef *req)
{
  uint8_t ret=USBD_OK;
  huvc=(USBD_UVC_HandleTypeDef*)pdev->pClassData;
  USBD_UVC_CameraTypeDef *cam=(USBD_UVC_CameraTypeDef*)pdev->pUserData[pdev->classId];
  switch(req->bmRequest & USB_REQ_TYPE_MASK){
  case USB_REQ_TYPE_CLASS:
    switch(req->bRequest){
    case UVC_GET_CUR: case UVC_GET_DEF: case UVC_GET_MIN: case UVC_GET_MAX:
      UVC_Req_GetCurrent(pdev,req); break;
    case UVC_SET_CUR:
      UVC_Req_SetCurrent(pdev,req); break;
    default: USBD_CtlError(pdev,req); ret=USBD_FAIL;
    } break;
  case USB_REQ_TYPE_STANDARD:
    switch(req->bRequest){
    case USB_REQ_GET_DESCRIPTOR: break;
    case USB_REQ_GET_INTERFACE: USBD_CtlSendData(pdev,(uint8_t*)&huvc->interface,1); break;
    case USB_REQ_SET_INTERFACE:
      huvc->interface=(uint8_t)(req->wValue);
      if(huvc->interface==1){ huvc->state=UVC_STATE_READY; if(cam&&cam->UvcOn)cam->UvcOn(); }
      else { huvc->state=UVC_STATE_OFF; if(cam&&cam->UvcOff)cam->UvcOff(); }
      break;
    } break;
  default: USBD_CtlError(pdev,req); ret=USBD_FAIL;
  }
  return ret;
}

uint8_t USBD_UVC_EP0_RxReady(USBD_HandleTypeDef *pdev) { return USBD_OK; }

/* MJPEG DataIn: variable-length frames, EOF marks end of frame */
uint8_t USBD_UVC_DataIn(USBD_HandleTypeDef *pdev, uint8_t epnum)
{
    USBD_UVC_HandleTypeDef *h = (USBD_UVC_HandleTypeDef*)pdev->pClassData;
    USBD_UVC_CameraTypeDef *cam = (USBD_UVC_CameraTypeDef*)pdev->pUserData[pdev->classId];
    static uint8_t  pkt[UVC_IN_EP1_PACKET_SIZE];
    static uint8_t  fid = 0;
    static uint32_t pos = 0;
    static uint32_t total = 0;

    if (h->state == UVC_STATE_NEED_FRAME) {
        if (cam) {
            uint32_t len;
            uint8_t *fb = cam->GetFrame(&len);
            if (fb) { h->current_frame = fb; h->current_frame_length = len; }
        }
        if (h->current_frame && h->current_frame_length > 0) {
            h->current_frame_sent = 0;
            h->state = UVC_STATE_BUSY;
            fid ^= 0x01;
            pos = 0;
            total = h->current_frame_length;
        }
    }

    uint32_t chunk = (h->state == UVC_STATE_BUSY && total > pos) ? (total - pos) : 0;
    if (chunk > UVC_IN_EP1_PACKET_SIZE - 2) chunk = UVC_IN_EP1_PACKET_SIZE - 2;
    uint8_t eof = (pos + chunk >= total) ? 0x02 : 0x00;

    pkt[0] = 2;
    pkt[1] = fid | eof;

    if (h->state == UVC_STATE_BUSY && chunk > 0 && h->current_frame) {
        memcpy(&pkt[2], &h->current_frame[pos], chunk);
        pos += chunk;
    }

    if (h->state >= UVC_STATE_NEED_FRAME)
        USBD_LL_Transmit(pdev, 0x81, pkt, chunk + 2);

    if (h->state == UVC_STATE_BUSY && pos >= total) {
        h->frame_count++;
        if (cam && cam->FreeFrame && h->current_frame) cam->FreeFrame(h->current_frame);
        h->state = UVC_STATE_NEED_FRAME;
        h->current_frame_number++;
    }
    return USBD_OK;
}

uint8_t USBD_UVC_DataOut(USBD_HandleTypeDef *pdev, uint8_t epnum) { return USBD_OK; }
uint8_t *USBD_UVC_GetHSCfgDesc(uint16_t *l){ *l=UVC_DESC_SZ; return CfgDesc; }
uint8_t *USBD_UVC_GetFSCfgDesc(uint16_t *l){ *l=UVC_DESC_SZ; return CfgDesc; }

uint8_t USBD_UVC_SOF(USBD_HandleTypeDef *pdev)
{
  USBD_UVC_HandleTypeDef *h=(USBD_UVC_HandleTypeDef*)pdev->pClassData;
  if(h->state==UVC_STATE_READY){ uint8_t p[2]={0x02,0}; USBD_LL_Transmit(pdev,0x81,p,2); h->state=UVC_STATE_NEED_FRAME; }
  return USBD_OK;
}

uint8_t *USBD_UVC_GetUsrStrDescriptor(USBD_HandleTypeDef *pdev, uint8_t index, uint16_t *length)
{
  if(index==0x12){ USBD_GetString((uint8_t*)UVC_NAME, USBD_UVC_StrDesc,length); return USBD_UVC_StrDesc; }
  USBD_GetString((uint8_t*)"UVC",USBD_UVC_StrDesc,length); return USBD_UVC_StrDesc;
}

void UVC_Req_GetCurrent(USBD_HandleTypeDef *pdev, USBD_SetupReqTypedef *req)
{ USBD_CtlSendData(pdev, ProbeCommit, MIN(req->wLength,34)); }

void UVC_Req_SetCurrent(USBD_HandleTypeDef *pdev, USBD_SetupReqTypedef *req)
{ if(req->wLength) USBD_CtlPrepareRx(pdev, ProbeCommit, MIN(req->wLength,34)); }
