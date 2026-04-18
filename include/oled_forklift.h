#ifndef OLED_FORKLIFT_H
#define OLED_FORKLIFT_H

#include <stdint.h>
#include <stdbool.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

/**
 * @brief Structure containing RFID identification and authorization status for display.
 */
typedef struct {
    uint8_t uid[7];
    uint8_t uid_len;
    bool authorized;
} oled_data_t;

/**
 * @brief Handle for the queue used to pass RFID data to the OLED display task.
 */
extern QueueHandle_t oled_display_queue;

/**
 * @brief Initializes I2C and launches the OLED management task.
 */
void start_oled_task();

#endif