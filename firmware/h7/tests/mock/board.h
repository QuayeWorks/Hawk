#pragma once
#include "hawk.h"
typedef int IRQn_Type;
enum { USART1_IRQn,USART2_IRQn,UART8_IRQn,USART3_IRQn,USART6_IRQn };
enum { HAL_OK=0,HAL_UART_STATE_READY=0 };
typedef struct {
    struct { uint32_t BaudRate; } Init;
    uint32_t gState,RxState,ErrorCode;
} UART_HandleTypeDef;
extern Hawk hawk;
extern UART_HandleTypeDef ports[UARTS];
#define __DMB() ((void)0)
#define HAL_NVIC_SetPriority(id,a,b) ((void)(id))
#define HAL_NVIC_EnableIRQ(id) ((void)(id))
#define HAL_NVIC_DisableIRQ(id) ((void)(id))
#define HAL_UART_IRQHandler(u) ((void)(u))
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *u);
int HAL_UART_Receive_IT(UART_HandleTypeDef *u,uint8_t *p,uint16_t n);
int HAL_UART_Transmit_IT(UART_HandleTypeDef *u,uint8_t *p,uint16_t n);
uint32_t HAL_GetTick(void);
void output_stop(void);
bool test_pwm(char kind,unsigned channel,unsigned pulse);
void storage_eject(void);
void link_init(void);
void link_poll(void);
bool log_start(void);
void log_stop(void);
void uart_retime(uint8_t n,uint32_t baud);
void rail_set(uint8_t mask);
void i2c_scan(void);
