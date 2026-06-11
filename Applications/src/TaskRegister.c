#include "TaskRegister.h"
#include "LedFlowTask.h"
#include "memctl.h"
#include "ov5640.h"
#include "TestTask.h"

osThreadId LedFlowTaskHandle;
osThreadId testTaskHandle;


void TaskRegisterInit() {
    // LCD_RGB_Init();
    MemControl_Init();
    DCMI_OV5640_Init();
    OV5640_Set_Pixformat(Pixformat_RGB565); /* RGB565 for HW JPEG encode */
    OV5640_AF_Download_Firmware();
    OV5640_AF_Trigger_Constant();
}


void TaskRegister() {
    osThreadDef(LedFlowTask, LedFlowTask, osPriorityNormal, 0, 128);
    LedFlowTaskHandle = osThreadCreate(osThread(LedFlowTask), NULL);

    osThreadDef(testTask, testTask, osPriorityNormal, 0, 512);
    testTaskHandle = osThreadCreate(osThread(testTask), NULL);
}