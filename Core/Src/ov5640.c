#include "ov5640.h"

#include <stdio.h>

#include "dcmi_ov5640_cfg.h"
#include "stm32h7xx_hal.h"
#include "stm32h7xx_hal_dcmi.h"
#include "stm32h7xx_hal_dma.h"

extern DCMI_HandleTypeDef hdcmi;
extern DMA_HandleTypeDef hdma_dcmi;

volatile uint8_t OV5640_FrameState = 0;
volatile uint8_t OV5640_FPS;

volatile uint8_t Camera_FillIndex = 0;


void OV5640_Delay(uint32_t Delay) {
    volatile uint16_t i;
    while (Delay--) for (i = 0; i < 40000; i++);
}

int8_t DCMI_OV5640_Init(void) {
    uint16_t Device_ID; // 定义变量存储器件ID

    SCCB_GPIO_Config(); // SCCB引脚初始化
    OV5640_Reset(); // 执行软件复位
    Device_ID = OV5640_ReadID(); // 读取器件ID

    if (Device_ID == 0x5640) {
        printf("OV5640 OK,ID:0x%X\r\n", Device_ID); // 匹配通过

        OV5640_Config(); // 配置各项参数
        OV5640_Set_Framesize(OV5640_Width,OV5640_Height); //	设置OV5640输出的图像大小
        // OV5640_DCMI_Crop(Display_Width, Display_Height, OV5640_Width, OV5640_Height); // 将输出图像裁剪成适应屏幕的大小，JPG模式不需要裁剪
        return OV5640_Success;
    } else {
        printf("OV5640 ERROR!!!!!  ID:%X\r\n", Device_ID);
        return OV5640_Error;
    }
}

void OV5640_DMA_Transmit_Continuous(uint32_t DMA_Buffer, uint32_t DMA_BufferSize) {
    hdma_dcmi.Init.Mode = DMA_CIRCULAR;
    HAL_DMA_Init(&hdma_dcmi);
    /* Start DCMI DMA in multi-buffer mode over two contiguous frames in SDRAM.
       Pass the double-size in words so HAL enters double-buffer path. */
    /* Start DCMI DMA into a circular region containing 3 frames so we get
       per-frame DCMI callbacks and can index into 3 buffers (triple buffering). */
    HAL_DCMI_Start_DMA(&hdcmi, DCMI_MODE_CONTINUOUS, (uint32_t)Camera_Buffer0, CAMERA_TRIPLE_WORDS);
}

void OV5640_DMA_Transmit_Snapshot(uint32_t DMA_Buffer, uint32_t DMA_BufferSize) {
    hdma_dcmi.Init.Mode = DMA_NORMAL;
    HAL_DMA_Init(&hdma_dcmi);
    HAL_DCMI_Start_DMA(&hdcmi, DCMI_MODE_SNAPSHOT, (uint32_t)DMA_Buffer, DMA_BufferSize);
}

void OV5640_DCMI_Suspend(void) {
    HAL_DCMI_Suspend(&hdcmi); // 挂起DCMI
}

void OV5640_DCMI_Resume(void) {
    (&hdcmi)->State = HAL_DCMI_STATE_BUSY; // 变更DCMI标志
    (&hdcmi)->Instance->CR |= DCMI_CR_CAPTURE; // 开启DCMI捕获
}

void OV5640_DCMI_Stop(void) {
    HAL_DCMI_Stop(&hdcmi);
}

int8_t OV5640_DCMI_Crop(uint16_t Displey_XSize, uint16_t Displey_YSize, uint16_t Sensor_XSize, uint16_t Sensor_YSize) {
    uint16_t DCMI_X_Offset, DCMI_Y_Offset;
    uint16_t DCMI_CAPCNT;
    uint16_t DCMI_VLINE;

    if ((Displey_XSize >= Sensor_XSize) || (Displey_YSize >= Sensor_YSize)) return OV5640_Error;

    DCMI_X_Offset = Sensor_XSize - Displey_XSize;
    DCMI_Y_Offset = (Sensor_YSize - Displey_YSize) / 2 - 1;
    DCMI_CAPCNT = Displey_XSize * 2 - 1;
    DCMI_VLINE = Displey_YSize - 1;
    HAL_DCMI_ConfigCrop(&hdcmi, DCMI_X_Offset, DCMI_Y_Offset, DCMI_CAPCNT, DCMI_VLINE); // 设置裁剪窗口
    HAL_DCMI_EnableCrop(&hdcmi);
    return OV5640_Success;
}

void OV5640_Reset(void) {
    OV5640_Delay(30);
    OV5640_PWDN_OFF;
    OV5640_Delay(5);
    OV5640_Delay(20);

    SCCB_WriteReg_16Bit(0x3103, 0x11);
    SCCB_WriteReg_16Bit(0x3008, 0x82);
    OV5640_Delay(5);
}

uint16_t OV5640_ReadID(void) {
    uint8_t PID_H, PID_L;
    PID_H = SCCB_ReadReg_16Bit(OV5640_ChipID_H);
    PID_L = SCCB_ReadReg_16Bit(OV5640_ChipID_L);
    return (PID_H << 8) | PID_L;
}

void OV5640_Config(void) {
    for (uint32_t i = 0; i < (sizeof(OV5640_INIT_Config) / 4); i++) {
        SCCB_WriteReg_16Bit(OV5640_INIT_Config[i][0], OV5640_INIT_Config[i][1]);
        OV5640_Delay(1);
    }
}


void OV5640_Set_Pixformat(uint8_t pixformat) {
    uint8_t OV5640_Reg;
    if (pixformat == Pixformat_JPEG) {
        SCCB_WriteReg_16Bit(OV5640_FORMAT_CONTROL, 0x30);
        SCCB_WriteReg_16Bit(OV5640_FORMAT_CONTROL_MUX, 0x00);
        SCCB_WriteReg_16Bit(OV5640_JPEG_MODE_SELECT, 0x02);
        SCCB_WriteReg_16Bit(OV5640_JPEG_VFIFO_CTRL00, 0xA0);
        SCCB_WriteReg_16Bit(OV5640_JPEG_VFIFO_HSIZE_H, OV5640_Width >> 8);
        SCCB_WriteReg_16Bit(OV5640_JPEG_VFIFO_HSIZE_L, (uint8_t)OV5640_Width);
        SCCB_WriteReg_16Bit(OV5640_JPEG_VFIFO_VSIZE_H, OV5640_Height >> 8);
        SCCB_WriteReg_16Bit(OV5640_JPEG_VFIFO_VSIZE_L, (uint8_t)OV5640_Height);
    }
    else if (pixformat == Pixformat_GRAY) {
        SCCB_WriteReg_16Bit(OV5640_FORMAT_CONTROL, 0x10);
        SCCB_WriteReg_16Bit(OV5640_FORMAT_CONTROL_MUX, 0x00);
    } else {
        SCCB_WriteReg_16Bit(OV5640_FORMAT_CONTROL, 0x6F);
        SCCB_WriteReg_16Bit(OV5640_FORMAT_CONTROL_MUX, 0x01);
    }

    OV5640_Reg = SCCB_ReadReg_16Bit(0x3821);
    SCCB_WriteReg_16Bit(0x3821, (OV5640_Reg & 0xDF) | ((pixformat == Pixformat_JPEG) ? 0x20 : 0x00));

    OV5640_Reg = SCCB_ReadReg_16Bit(0x3002);
    SCCB_WriteReg_16Bit(0x3002, (OV5640_Reg & 0xE3) | ((pixformat == Pixformat_JPEG) ? 0x00 : 0x1C));

    OV5640_Reg = SCCB_ReadReg_16Bit(0x3006);
    SCCB_WriteReg_16Bit(0x3006, (OV5640_Reg & 0xD7) | ((pixformat == Pixformat_JPEG) ? 0x28 : 0x00));
}

void OV5640_Set_JPEG_QuantizationScale(uint8_t scale) {
    SCCB_WriteReg_16Bit(0x4407, scale);
}

int8_t OV5640_Set_Framesize(uint16_t width, uint16_t height) {
    SCCB_WriteReg_16Bit(OV5640_GroupAccess, 0X03);

    SCCB_WriteReg_16Bit(OV5640_TIMING_DVPHO_H, width >> 8);
    SCCB_WriteReg_16Bit(OV5640_TIMING_DVPHO_L, width & 0xff);
    SCCB_WriteReg_16Bit(OV5640_TIMING_DVPVO_H, height >> 8);
    SCCB_WriteReg_16Bit(OV5640_TIMING_DVPVO_L, height & 0xff);

    SCCB_WriteReg_16Bit(OV5640_GroupAccess, 0X13);
    SCCB_WriteReg_16Bit(OV5640_GroupAccess, 0Xa3);

    return OV5640_Success;
}


int8_t OV5640_Set_Horizontal_Mirror(int8_t ConfigState) {
    uint8_t OV5640_Reg = SCCB_ReadReg_16Bit(OV5640_TIMING_Mirror);
    if (ConfigState == OV5640_Enable) OV5640_Reg |= 0X06;
    else OV5640_Reg &= 0xF9;
    return SCCB_WriteReg_16Bit(OV5640_TIMING_Mirror, OV5640_Reg); // 写入寄存器
}

int8_t OV5640_Set_Vertical_Flip(int8_t ConfigState) {
    uint8_t OV5640_Reg = SCCB_ReadReg_16Bit(OV5640_TIMING_Flip);
    if (ConfigState == OV5640_Enable) OV5640_Reg |= 0X06;
    else OV5640_Reg &= 0xF9;
    return SCCB_WriteReg_16Bit(OV5640_TIMING_Flip, OV5640_Reg); // 写入寄存器
}

void OV5640_Set_Brightness(int8_t Brightness) {
    Brightness = Brightness + 4;
    SCCB_WriteReg_16Bit(OV5640_GroupAccess, 0X03); // 开始 group 3 的配置

    SCCB_WriteReg_16Bit(0x5587, OV5640_Brightness_Config[Brightness][0]);
    SCCB_WriteReg_16Bit(0x5588, OV5640_Brightness_Config[Brightness][1]);

    SCCB_WriteReg_16Bit(OV5640_GroupAccess, 0X13); // 结束配置
    SCCB_WriteReg_16Bit(OV5640_GroupAccess, 0Xa3); // 启用设置
}

void OV5640_Set_Contrast(int8_t Contrast) {
    Contrast = Contrast + 3;
    SCCB_WriteReg_16Bit(OV5640_GroupAccess, 0X03); // 开始 group 3 的配置

    SCCB_WriteReg_16Bit(0x5586, OV5640_Contrast_Config[Contrast][0]);
    SCCB_WriteReg_16Bit(0x5585, OV5640_Contrast_Config[Contrast][1]);

    SCCB_WriteReg_16Bit(OV5640_GroupAccess, 0X13); // 结束配置
    SCCB_WriteReg_16Bit(OV5640_GroupAccess, 0Xa3); // 启用设置
}

void OV5640_Set_Effect(uint8_t effect_Mode) {
    SCCB_WriteReg_16Bit(OV5640_GroupAccess, 0X03); // 开始 group 3 的配置

    SCCB_WriteReg_16Bit(0x5580, OV5640_Effect_Config[effect_Mode][0]);
    SCCB_WriteReg_16Bit(0x5583, OV5640_Effect_Config[effect_Mode][1]);
    SCCB_WriteReg_16Bit(0x5584, OV5640_Effect_Config[effect_Mode][2]);
    SCCB_WriteReg_16Bit(0x5003, OV5640_Effect_Config[effect_Mode][3]);

    SCCB_WriteReg_16Bit(OV5640_GroupAccess, 0X13); // 结束配置
    SCCB_WriteReg_16Bit(OV5640_GroupAccess, 0Xa3); // 启用设置
}

int8_t OV5640_AF_Download_Firmware(void) {
    uint16_t OV5640_MCU_Addr = 0x8000;
    SCCB_WriteReg_16Bit(0x3000, 0x20);
    SCCB_WriteBuffer_16Bit(OV5640_MCU_Addr, (uint8_t*)OV5640_AF_Firmware, sizeof(OV5640_AF_Firmware));
    SCCB_WriteReg_16Bit(0x3000, 0x00);
    for (uint16_t i = 0; i < 100; i++) {
        uint8_t AF_Status = SCCB_ReadReg_16Bit(OV5640_AF_FW_STATUS); // 读取状态寄存器
        if (AF_Status == 0x7E) {
            printf("AF固件初始化中>>>\r\n");
        }
        if (AF_Status == 0x70) {
            printf("AF固件写入成功！\r\n");
            return OV5640_Success;
        }
    }
    printf("自动对焦固件写入失败！！！error！！\r\n");
    return OV5640_Error;
}


int8_t OV5640_AF_QueryStatus(void) {
    uint8_t AF_Status = 0;
    AF_Status = SCCB_ReadReg_16Bit(OV5640_AF_FW_STATUS);
    printf("AF_Status:0x%x\r\n", AF_Status);

    if ((AF_Status == 0x10) || (AF_Status == 0x20)) return OV5640_AF_End;
    else return OV5640_AF_Focusing;
}

void OV5640_AF_Trigger_Constant(void) {
    SCCB_WriteReg_16Bit(0x3022, 0x04); //	持续对焦
}

void OV5640_AF_Trigger_Single(void) {
    SCCB_WriteReg_16Bit(OV5640_AF_CMD_MAIN, 0x03); // 触发一次自动对焦
}

void OV5640_AF_Release(void) {
    SCCB_WriteReg_16Bit(OV5640_AF_CMD_MAIN, 0x08); // 对焦释放指令
}

void HAL_DCMI_LineEventCallback(DCMI_HandleTypeDef *hdcmi){}

void HAL_DCMI_FrameEventCallback(DCMI_HandleTypeDef* hdcmi) {
    static uint32_t DCMI_Tick = 0;
    static uint8_t DCMI_Frame_Count = 0;
    static uint8_t frame_counter = 0;

    if (HAL_GetTick() - DCMI_Tick >= 1000) {
        DCMI_Tick = HAL_GetTick();
        OV5640_FPS = DCMI_Frame_Count;
        DCMI_Frame_Count = 0;
    }
    DCMI_Frame_Count++;
    Camera_FillIndex = frame_counter % CAMERA_FRAME_COUNT;
    frame_counter++;
    /* Invalidate D-Cache for the buffer that was just filled so CPU reads see fresh data. */
    {
        void *buf = (void *)(Camera_FillIndex == 0 ? Camera_Buffer0 : (Camera_FillIndex == 1 ? Camera_Buffer1 : Camera_Buffer2));
        int32_t dsize = (int32_t)((CAMERA_FRAME_BYTES + 31) & ~31);
        SCB_InvalidateDCache_by_Addr(buf, dsize);
    }
    OV5640_FrameState = 1; /* signal a new frame available */
}