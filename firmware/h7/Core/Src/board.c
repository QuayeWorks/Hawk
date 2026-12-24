/* QuayeWorks QW Hawk 1.0, flight CPU. Peripheral clocks derive from X2 (8 MHz). */
#include "board.h"
#include "local.h"

I2C_HandleTypeDef buses[4];
SPI_HandleTypeDef spis[2];
UART_HandleTypeDef ports[UARTS];
ADC_HandleTypeDef adc;
FDCAN_HandleTypeDef can;
SD_HandleTypeDef sd;
static volatile bool io_live;

void SysTick_Handler(void){
    HAL_IncTick();
    if(io_live) io_deadlines(HAL_GetTick());
}

void gpio(GPIO_TypeDef *bank, uint16_t pins, uint32_t mode, uint32_t af, uint32_t pull) {
    GPIO_InitTypeDef g = {.Pin=pins, .Mode=mode, .Alternate=af, .Pull=pull,
                         .Speed=GPIO_SPEED_FREQ_VERY_HIGH};
    HAL_GPIO_Init(bank,&g);
}

void panic(void){
    __disable_irq();
    __HAL_RCC_GPIOI_CLK_ENABLE();
    GPIOI->BSRR=RAIL_PINS;
    gpio(GPIOI,RAIL_PINS,GPIO_MODE_OUTPUT_PP,0,GPIO_NOPULL);
    if(io_live){output_stop();nav_pins(false);}
    for(;;) __WFI();
}
void HardFault_Handler(void){panic();}
void MemManage_Handler(void){panic();}
void BusFault_Handler(void){panic();}
void UsageFault_Handler(void){panic();}
void NMI_Handler(void){panic();}

static void clocks(void){
    if(HAL_PWREx_ConfigSupply(PWR_LDO_SUPPLY)!=HAL_OK) panic();
    __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);
    uint32_t start=HAL_GetTick();
    while(!__HAL_PWR_GET_FLAG(PWR_FLAG_VOSRDY))
        if(!recent(HAL_GetTick(),start,80)) panic();

    /* 8/2*200 = 800 MHz. P=400, Q=100. HCLK=200, PCLKs=100. */
    RCC_OscInitTypeDef osc={.OscillatorType=RCC_OSCILLATORTYPE_HSE,
        .HSEState=RCC_HSE_ON,
        .PLL={.PLLState=RCC_PLL_ON,.PLLSource=RCC_PLLSOURCE_HSE,
              .PLLM=2,.PLLN=200,.PLLP=2,.PLLQ=8,.PLLR=4,
              .PLLRGE=RCC_PLL1VCIRANGE_2,.PLLVCOSEL=RCC_PLL1VCOWIDE}};
    if(HAL_RCC_OscConfig(&osc)!=HAL_OK) panic();
    RCC_ClkInitTypeDef clk={
        .ClockType=RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK|RCC_CLOCKTYPE_PCLK1|
                   RCC_CLOCKTYPE_PCLK2|RCC_CLOCKTYPE_D1PCLK1|RCC_CLOCKTYPE_D3PCLK1,
        .SYSCLKSource=RCC_SYSCLKSOURCE_PLLCLK,.SYSCLKDivider=RCC_SYSCLK_DIV1,
        .AHBCLKDivider=RCC_HCLK_DIV2,.APB1CLKDivider=RCC_APB1_DIV2,
        .APB2CLKDivider=RCC_APB2_DIV2,.APB3CLKDivider=RCC_APB3_DIV2,.APB4CLKDivider=RCC_APB4_DIV2};
    if(HAL_RCC_ClockConfig(&clk,FLASH_LATENCY_4)!=HAL_OK ||
       HAL_RCC_GetHCLKFreq()!=200000000 || HAL_RCC_GetPCLK1Freq()!=100000000) panic();
    RCC_PeriphCLKInitTypeDef per={
        .PeriphClockSelection=RCC_PERIPHCLK_ADC|RCC_PERIPHCLK_SDMMC|RCC_PERIPHCLK_FDCAN|
                                RCC_PERIPHCLK_SPI123|RCC_PERIPHCLK_SPI45,
        .PLL2={.PLL2M=2,.PLL2N=100,.PLL2P=8,.PLL2Q=8,.PLL2R=8,
               .PLL2RGE=RCC_PLL2VCIRANGE_2,.PLL2VCOSEL=RCC_PLL2VCOWIDE},
        .AdcClockSelection=RCC_ADCCLKSOURCE_PLL2,.SdmmcClockSelection=RCC_SDMMCCLKSOURCE_PLL,
        .FdcanClockSelection=RCC_FDCANCLKSOURCE_PLL2,.Spi123ClockSelection=RCC_SPI123CLKSOURCE_PLL,
        .Spi45ClockSelection=RCC_SPI45CLKSOURCE_D2PCLK2};
    if(HAL_RCCEx_PeriphCLKConfig(&per)!=HAL_OK) panic();
    __HAL_RCC_TIM2_CLK_ENABLE();
    TIM2->PSC=199; TIM2->ARR=UINT32_MAX; TIM2->EGR=TIM_EGR_UG; TIM2->CR1=TIM_CR1_CEN;
}

void uart_retime(uint8_t n,uint32_t baud){
    if(n>=UARTS || baud<1200 || baud>921600) return;
    static USART_TypeDef *const uart[UARTS]={USART1,USART2,UART8,USART3,USART6};
    UART_HandleTypeDef *p=&ports[n];
    if(p->Instance) HAL_UART_DeInit(p);
    p->Instance=uart[n];
    p->Init=(UART_InitTypeDef){.BaudRate=baud,.WordLength=UART_WORDLENGTH_8B,
        .StopBits=UART_STOPBITS_1,.Parity=UART_PARITY_NONE,.Mode=UART_MODE_TX_RX,
        .HwFlowCtl=UART_HWCONTROL_NONE,.OverSampling=UART_OVERSAMPLING_16,
        .ClockPrescaler=UART_PRESCALER_DIV1};
    if(HAL_UART_Init(p)!=HAL_OK) panic();
}

/* PCB2 H8/H9/H10 share 5V_NAV. Do not power an idle receiver through TX. */
void nav_pins(bool enable){
    uint32_t mode=enable?GPIO_MODE_AF_PP:GPIO_MODE_ANALOG;
    uint32_t pull=enable?GPIO_PULLUP:GPIO_NOPULL;
    gpio(GPIOE,P(1)|P(0),mode,GPIO_AF8_UART8,pull);
    gpio(GPIOD,P(8)|P(9),mode,GPIO_AF7_USART3,pull);
    gpio(GPIOC,P(6)|P(7),mode,GPIO_AF7_USART6,pull);
}

static void serial_init(void){
    __HAL_RCC_USART1_CLK_ENABLE(); __HAL_RCC_USART2_CLK_ENABLE();
    __HAL_RCC_UART8_CLK_ENABLE(); __HAL_RCC_USART3_CLK_ENABLE(); __HAL_RCC_USART6_CLK_ENABLE();
    gpio(GPIOB,P(14)|P(15),GPIO_MODE_AF_PP,GPIO_AF4_USART1,GPIO_PULLUP);
    gpio(GPIOD,P(5)|P(6),GPIO_MODE_AF_PP,GPIO_AF7_USART2,GPIO_PULLUP);
    nav_pins(false);
    for(uint8_t i=0;i<UARTS;i++)
        uart_retime(i,i<GNSS1?115200:hawk.cfg.baud[i-GNSS1]);
}

static void bus_init(void){
    __HAL_RCC_I2C1_CLK_ENABLE(); __HAL_RCC_I2C2_CLK_ENABLE();
    __HAL_RCC_I2C3_CLK_ENABLE(); __HAL_RCC_I2C4_CLK_ENABLE();
    gpio(GPIOB,P(8)|P(9),GPIO_MODE_AF_OD,GPIO_AF4_I2C1,GPIO_NOPULL);
    gpio(GPIOF,P(1)|P(0),GPIO_MODE_AF_OD,GPIO_AF4_I2C2,GPIO_NOPULL);
    gpio(GPIOH,P(7)|P(8),GPIO_MODE_AF_OD,GPIO_AF4_I2C3,GPIO_NOPULL);
    gpio(GPIOF,P(14)|P(15),GPIO_MODE_AF_OD,GPIO_AF4_I2C4,GPIO_NOPULL);
    static I2C_TypeDef *const hw[4]={I2C1,I2C2,I2C3,I2C4};
    for(unsigned i=0;i<4;i++){
        buses[i].Instance=hw[i];
        /* 100 MHz kernel, 100 ns prescaled step. 55 low + 48 high. */
        buses[i].Init=(I2C_InitTypeDef){.Timing=0x90B32F36,
                .AddressingMode=I2C_ADDRESSINGMODE_7BIT,.DualAddressMode=I2C_DUALADDRESS_DISABLE,
                .GeneralCallMode=I2C_GENERALCALL_DISABLE,.NoStretchMode=I2C_NOSTRETCH_DISABLE};
        if(HAL_I2C_Init(&buses[i])!=HAL_OK ||
           HAL_I2CEx_ConfigAnalogFilter(&buses[i],I2C_ANALOGFILTER_ENABLE)!=HAL_OK)
            hawk.hw_error|=1u<<i;
    }
    __HAL_RCC_SPI1_CLK_ENABLE(); __HAL_RCC_SPI4_CLK_ENABLE();
    gpio(GPIOA,P(5)|P(6)|P(7),GPIO_MODE_AF_PP,GPIO_AF5_SPI1,GPIO_NOPULL);
    gpio(GPIOE,P(2)|P(5)|P(6),GPIO_MODE_AF_PP,GPIO_AF5_SPI4,GPIO_NOPULL);
    for(unsigned i=0;i<2;i++){
        spis[i].Instance=i?SPI4:SPI1;
        spis[i].Init=(SPI_InitTypeDef){
            .Mode=SPI_MODE_MASTER,.Direction=SPI_DIRECTION_2LINES,.DataSize=SPI_DATASIZE_8BIT,
            .CLKPolarity=SPI_POLARITY_HIGH,.CLKPhase=SPI_PHASE_2EDGE,.NSS=SPI_NSS_SOFT,
            .BaudRatePrescaler=SPI_BAUDRATEPRESCALER_32,.FirstBit=SPI_FIRSTBIT_MSB,
            .NSSPMode=SPI_NSS_PULSE_DISABLE,.FifoThreshold=SPI_FIFO_THRESHOLD_01DATA,
            .MasterKeepIOState=SPI_MASTER_KEEP_IO_STATE_ENABLE};
        if(HAL_SPI_Init(&spis[i])!=HAL_OK) hawk.hw_error|=16u<<i;
    }
    __HAL_RCC_SDMMC1_CLK_ENABLE();
    gpio(GPIOC,P(8)|P(9)|P(10)|P(11)|P(12),GPIO_MODE_AF_PP,GPIO_AF12_SDMMC1,GPIO_NOPULL);
    gpio(GPIOD,P(2),GPIO_MODE_AF_PP,GPIO_AF12_SDMMC1,GPIO_NOPULL);
    gpio(GPIOG,P(12),GPIO_MODE_INPUT,0,GPIO_NOPULL);
}

static void can_init(void){
    /* Passive classic CAN monitor, 50 MHz / 5 / 20 tq = 500 kbit/s. */
    __HAL_RCC_FDCAN_CLK_ENABLE();
    gpio(GPIOD,P(0)|P(1),GPIO_MODE_AF_PP,GPIO_AF9_FDCAN1,GPIO_PULLUP);
    can.Instance=FDCAN1;
    can.Init=(FDCAN_InitTypeDef){.FrameFormat=FDCAN_FRAME_CLASSIC,.Mode=FDCAN_MODE_BUS_MONITORING,
        .NominalPrescaler=5,.NominalSyncJumpWidth=2,.NominalTimeSeg1=15,.NominalTimeSeg2=4,
        .DataPrescaler=5,.DataSyncJumpWidth=2,.DataTimeSeg1=15,.DataTimeSeg2=4,
        .RxFifo0ElmtsNbr=24,.RxFifo0ElmtSize=FDCAN_DATA_BYTES_8,.RxFifo1ElmtSize=FDCAN_DATA_BYTES_8,
        .RxBufferSize=FDCAN_DATA_BYTES_8,.TxElmtSize=FDCAN_DATA_BYTES_8,
        .TxFifoQueueMode=FDCAN_TX_FIFO_OPERATION};
    hawk.can_ok=HAL_FDCAN_Init(&can)==HAL_OK &&
        HAL_FDCAN_ConfigGlobalFilter(&can,FDCAN_ACCEPT_IN_RX_FIFO0,FDCAN_ACCEPT_IN_RX_FIFO0,
                                     FDCAN_REJECT_REMOTE,FDCAN_REJECT_REMOTE)==HAL_OK &&
        HAL_FDCAN_Start(&can)==HAL_OK;
    if(!hawk.can_ok) hawk.hw_error|=128;
}
void can_poll(void){
    if(!hawk.can_ok) return;
    FDCAN_RxHeaderTypeDef r;
    uint8_t data[64];
    for(int i=0;i<12 && HAL_FDCAN_GetRxFifoFillLevel(&can,FDCAN_RX_FIFO0);i++){
        if(HAL_FDCAN_GetRxMessage(&can,FDCAN_RX_FIFO0,&r,data)!=HAL_OK) break;
        hawk.can_frames++;
        hawk.can_id=r.Identifier;
    }
}
void board_init(void){
    __HAL_RCC_GPIOI_CLK_ENABLE();
    GPIOI->BSRR=RAIL_PINS;
    gpio(GPIOI,RAIL_PINS|P(8),GPIO_MODE_OUTPUT_PP,0,GPIO_NOPULL);
    __HAL_RCC_GPIOA_CLK_ENABLE(); __HAL_RCC_GPIOB_CLK_ENABLE(); __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOD_CLK_ENABLE(); __HAL_RCC_GPIOE_CLK_ENABLE(); __HAL_RCC_GPIOF_CLK_ENABLE();
    __HAL_RCC_GPIOG_CLK_ENABLE(); __HAL_RCC_GPIOH_CLK_ENABLE(); __HAL_RCC_SYSCFG_CLK_ENABLE();
    GPIOE->BSRR=P(8)|P(9);
    gpio(GPIOE,P(8)|P(9),GPIO_MODE_OUTPUT_PP,0,GPIO_NOPULL);
    clocks();
    HAL_NVIC_SetPriority(SysTick_IRQn,1,0);
    io_init();
    io_live=true;
    bus_init();
    serial_init();
    can_init();
    hawk.uid[0]=HAL_GetUIDw0(); hawk.uid[1]=HAL_GetUIDw1(); hawk.uid[2]=HAL_GetUIDw2();
}
