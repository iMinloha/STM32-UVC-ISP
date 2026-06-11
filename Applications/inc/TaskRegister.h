#ifndef H7IMU_TASKREGISTER_H
#define H7IMU_TASKREGISTER_H

#include "cmsis_os.h"
#include "stdio.h"

#define OS_ASSERT(condition, ...)   \
            do {                    \
                if (!(condition)) { \
                printf("[ASSERT] %s:%d\n  Failed: %s\n  ", __FILE__, __LINE__, #condition); \
                printf(__VA_ARGS__); \
                printf("\n");           \
                while(1) { __asm("nop"); } /* 死循环便于调试 */ \
            }                           \
        } while(0)


extern osThreadId LedFlowTaskHandle;

void TaskRegisterInit();

void TaskRegister();

#endif //H7IMU_TASKREGISTER_H
