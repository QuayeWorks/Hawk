#include "board.h"

Hawk hawk;

int main(void) {
    HAL_Init();
    config_defaults(&hawk.cfg);
    hawk.selected_imu = hawk.selected_baro = hawk.selected_gps = NO_SOURCE;
    board_init();
    sensors_init();
    link_init();

    uint32_t previous = micros(), adc_time = 0;
    for (;;) {
        uint32_t start = micros();
        hawk.loop_us = start - previous;
        previous = start;
        hawk.now = HAL_GetTick();
        io_service();
        can_poll();
        sensors_poll();

        hawk.now = HAL_GetTick();
        if (!recent(hawk.now, adc_time, 20)) {
            adc_time = hawk.now;
            read_battery();
        }
        hawk.now = HAL_GetTick();
        estimate(&hawk, micros());
        ++hawk.seq;
        link_poll();
        hawk.now = HAL_GetTick();
        storage_tick();
        __WFI();
    }
}
