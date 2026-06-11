#include "LedFlowTask.h"


void LedFlowTask(void const * argument) {
    for(;;) {
        LED_TOGGLE;
        osDelay(50);
    }
}