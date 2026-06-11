#include "sccb.h"

void SCCB_GPIO_Config (void) {
    GPIO_InitTypeDef GPIO_InitStruct = {0};

    SCCB_SCL_CLK_ENABLE;
    SCCB_SDA_CLK_ENABLE;
    GPIO_InitStruct.Pin 			= SCCB_SCL_PIN;
    GPIO_InitStruct.Mode 		= GPIO_MODE_OUTPUT_OD;
    GPIO_InitStruct.Pull 		= GPIO_NOPULL;
    GPIO_InitStruct.Speed 		= GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(SCCB_SCL_PORT, &GPIO_InitStruct);

    GPIO_InitStruct.Pin 			= SCCB_SDA_PIN;
    HAL_GPIO_Init(SCCB_SDA_PORT, &GPIO_InitStruct);

    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull  = GPIO_PULLUP;
    HAL_GPIO_WritePin(SCCB_SCL_PORT, SCCB_SCL_PIN, GPIO_PIN_SET);
    HAL_GPIO_WritePin(SCCB_SDA_PORT, SCCB_SDA_PIN, GPIO_PIN_SET);
}

void SCCB_Delay(uint32_t a) {
    volatile uint16_t i;
    while (a --) for (i = 0; i < 6; i++);
}

void SCCB_Start(void) {
    SCCB_SDA(1);
    SCCB_SCL(1);
    SCCB_Delay(SCCB_DelayVaule);

    SCCB_SDA(0);
    SCCB_Delay(SCCB_DelayVaule);
    SCCB_SCL(0);
    SCCB_Delay(SCCB_DelayVaule);
}

void SCCB_Stop(void) {
    SCCB_SCL(0);
    SCCB_Delay(SCCB_DelayVaule);
    SCCB_SDA(0);
    SCCB_Delay(SCCB_DelayVaule);

    SCCB_SCL(1);
    SCCB_Delay(SCCB_DelayVaule);
    SCCB_SDA(1);
    SCCB_Delay(SCCB_DelayVaule);
}

void SCCB_ACK(void) {
    SCCB_SCL(0);
    SCCB_Delay(SCCB_DelayVaule);
    SCCB_SDA(0);
    SCCB_Delay(SCCB_DelayVaule);
    SCCB_SCL(1);
    SCCB_Delay(SCCB_DelayVaule);

    SCCB_SCL(0);
    SCCB_SDA(1);

    SCCB_Delay(SCCB_DelayVaule);
}

void SCCB_NoACK(void) {
    SCCB_SCL(0);
    SCCB_Delay(SCCB_DelayVaule);
    SCCB_SDA(1);
    SCCB_Delay(SCCB_DelayVaule);
    SCCB_SCL(1);
    SCCB_Delay(SCCB_DelayVaule);

    SCCB_SCL(0);
    SCCB_Delay(SCCB_DelayVaule);
}

uint8_t SCCB_WaitACK(void) {
    SCCB_SDA(1);
    SCCB_Delay(SCCB_DelayVaule);
    SCCB_SCL(1);
    SCCB_Delay(SCCB_DelayVaule);

    if( HAL_GPIO_ReadPin(SCCB_SDA_PORT,SCCB_SDA_PIN) != 0) {
        SCCB_SCL(0);
        SCCB_Delay( SCCB_DelayVaule );
        return ACK_ERR;
    } else {
        SCCB_SCL(0);
        SCCB_Delay( SCCB_DelayVaule );
        return ACK_OK;
    }
}

uint8_t SCCB_WriteByte(uint8_t IIC_Data) {
    for (uint8_t i = 0; i < 8; i++) {
        SCCB_SDA(IIC_Data & 0x80);
        SCCB_Delay( SCCB_DelayVaule );
        SCCB_SCL(1);
        SCCB_Delay( SCCB_DelayVaule );
        SCCB_SCL(0);
        if(i == 7) SCCB_SDA(1);
        IIC_Data <<= 1;
    }
    return SCCB_WaitACK();
}

uint8_t SCCB_ReadByte(uint8_t ACK_Mode) {
    uint8_t IIC_Data = 0;

    for (uint8_t i = 0; i < 8; i++) {
        IIC_Data <<= 1;

        SCCB_SCL(1);
        SCCB_Delay( SCCB_DelayVaule );
        IIC_Data |= (HAL_GPIO_ReadPin(SCCB_SDA_PORT,SCCB_SDA_PIN) & 0x01);
        SCCB_SCL(0);
        SCCB_Delay( SCCB_DelayVaule );
    }

    if ( ACK_Mode == 1 ) SCCB_ACK();
    else SCCB_NoACK();
    return IIC_Data;
}

uint8_t SCCB_WriteHandle (uint8_t addr) {
    uint8_t status;
    SCCB_Start();
    if( SCCB_WriteByte(OV2640_DEVICE_ADDRESS) == ACK_OK )
        if( SCCB_WriteByte((uint8_t)(addr)) != ACK_OK ) status = ERROR;

    return SUCCESS;
}


uint8_t SCCB_WriteReg (uint8_t addr,uint8_t value) {
    uint8_t status = SUCCESS;
    SCCB_Start();
    if( SCCB_WriteHandle(addr) == SUCCESS)
        if (SCCB_WriteByte(value) != ACK_OK) status = ERROR;

    SCCB_Stop();
    return status;
}


uint8_t SCCB_ReadReg (uint8_t addr) {
    uint8_t value = 0;

    SCCB_Start();
    if( SCCB_WriteHandle(addr) == SUCCESS) {
        SCCB_Stop();
        SCCB_Start();
        if (SCCB_WriteByte(OV2640_DEVICE_ADDRESS|0X01) == ACK_OK)
            value = SCCB_ReadByte(0);
        SCCB_Stop();
    }
    return value;
}

uint8_t SCCB_WriteHandle_16Bit (uint16_t addr){
    uint8_t status = SUCCESS;
    SCCB_Start();
    if( SCCB_WriteByte(OV5640_DEVICE_ADDRESS) == ACK_OK )
        if( SCCB_WriteByte((uint8_t)(addr >> 8)) == ACK_OK )
            if( SCCB_WriteByte((uint8_t)(addr)) != ACK_OK ) status = ERROR;
    return status;
}


uint8_t SCCB_WriteReg_16Bit(uint16_t addr,uint8_t value) {
    uint8_t status = SUCCESS;
    SCCB_Start();
    if( SCCB_WriteHandle_16Bit(addr) == SUCCESS)
        if (SCCB_WriteByte(value) != ACK_OK) status = ERROR;

    SCCB_Stop();
    status = SUCCESS;
    return status;
}


uint8_t SCCB_ReadReg_16Bit(uint16_t addr) {
    uint8_t value = 0;
    SCCB_Start();
    if( SCCB_WriteHandle_16Bit(addr) == SUCCESS) {
        SCCB_Stop();
        SCCB_Start();
        if (SCCB_WriteByte(OV5640_DEVICE_ADDRESS | 0X01) == ACK_OK)
            value = SCCB_ReadByte(0);
        SCCB_Stop();
    }
    return value;
}


uint8_t SCCB_WriteBuffer_16Bit(uint16_t addr,uint8_t *pData, uint32_t size) {
    SCCB_Start();
    if( SCCB_WriteHandle_16Bit(addr) == SUCCESS) {
        for(uint32_t i = 0; i < size; i++) {
            SCCB_WriteByte(*pData);
            pData++;
        }
    }
    SCCB_Stop();
    return SUCCESS;
}