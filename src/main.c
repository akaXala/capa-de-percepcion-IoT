#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "oled_forklift.h"
#include "rfid_forklift.h"
#include "ultrasonic_forklift.h"
#include "ignition_monitor.h"

/**
 * @brief Application entry point for the ESP32-S3 Forklift Safety System.
 * * This function orchestrates the sequential initialization of all hardware 
 * peripherals and FreeRTOS tasks. It implements staggered startup delays 
 * to ensure power stability on the VEXT rail and to allow time for I2C/SPI 
 * bus stabilization before full operation.
 */
void app_main(void) {
    printf("Init...\n");
    
    start_oled_task();
    vTaskDelay(pdMS_TO_TICKS(1000));

    start_rfid_task();
    vTaskDelay(pdMS_TO_TICKS(100));

    start_ultrasonic_tasks();
    vTaskDelay(pdMS_TO_TICKS(100));

    start_ignition_monitoring();

    printf("OK\n");
}