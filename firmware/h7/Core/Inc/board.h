#pragma once
#include "hawk.h"
#include "stm32h7xx_hal.h"
extern Hawk hawk;
extern I2C_HandleTypeDef buses[4];
extern SPI_HandleTypeDef spis[2];
extern UART_HandleTypeDef ports[UARTS];
extern ADC_HandleTypeDef adc;
extern SD_HandleTypeDef sd;
extern FDCAN_HandleTypeDef can;
static inline uint32_t micros(void){return TIM2->CNT;}
void board_init(void);
void panic(void) __attribute__((noreturn));
void io_init(void);
void io_service(void);
void output_stop(void);
bool test_pwm(char kind,unsigned channel,unsigned pulse);
void read_battery(void);
void sensors_init(void);
void sensors_poll(void);
void storage_tick(void);
void storage_eject(void);
void link_init(void);
void link_poll(void);
bool log_start(void);
void log_stop(void);
void uart_retime(uint8_t n,uint32_t baud);
void rail_set(uint8_t mask);
void can_poll(void);
void i2c_scan(void);

