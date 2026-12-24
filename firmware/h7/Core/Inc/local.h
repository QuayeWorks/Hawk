#pragma once
#include "board.h"
#define P(n) (1u<<(n))
#define RAIL_PINS (P(4)|P(5)|P(6)|P(7))
void gpio(GPIO_TypeDef *bank,uint16_t pins,uint32_t mode,uint32_t af,uint32_t pull);
void io_deadlines(uint32_t now);
void nav_pins(bool enable);
