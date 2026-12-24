/*
 * QuayeWorks QW Hawk v1.0 / USB Rev 4, PCB1 U2
 * pin assignment, GD32F103CBT6 @ 8 MHz HXTAL, X3.
 *
 *   PB13  SWCLK (output)          P1.10 via R12. PA5 is NC
 *   PB14  SWDIO (output driver)   tri-stated while reading
 *   PB12  SWDIO (input sense)
 *   PB0   target NRST (open drain)
 *   PA9   status LEDs: high red, low green, tri-state off
 *   PA15  USB detach low, release via R23 to U13 and Q1. TP1/TP2 are SWD in.
 *   PA2   VCP TX  (GD USART1)        PA3  VCP RX  (GD USART1)
 *   PA10  SWO     (USART0 RX)
 *   PA0   local +3.3 sense (1:2 divider), ADC channel 0
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef BOARD_H
#define BOARD_H

#define BOARD_NAME          "QW Hawk 1.0 GD32"
#define BOARD_HSE_HZ        8000000u

#define SWCLK_PORT          GPIOB_BASE
#define SWCLK_PIN           13
#define SWDIO_PORT          GPIOB_BASE
#define SWDIO_PIN           14
#define SWDIO_IN_PORT       GPIOB_BASE
#define SWDIO_IN_PIN        12
#define HAWK_SWD_HZ  1000000u  /* provisional nominal request limit */
#define HAWK_FLASH_BYTES (128u * 1024u)
#define HAWK_PAGE_BYTES  1024u

#define NRST_PORT           GPIOB_BASE
#define NRST_PIN            0

#define LED_PORT            GPIOA_BASE
#define LED_PIN             9
#define LED_RED_LEVEL       1               /* pin level that lights red */

#define USB_RENUM_PORT      GPIOA_BASE
#define USB_RENUM_PIN       15

#define VCP_TX_PORT         GPIOA_BASE
#define VCP_TX_PIN          2
#define VCP_RX_PORT         GPIOA_BASE
#define VCP_RX_PIN          3

#define SWO_PORT            GPIOA_BASE
#define SWO_PIN             10

#define VTARGET_PORT        GPIOA_BASE
#define VTARGET_PIN         0
#define VTARGET_ADC_CH      0

#endif
