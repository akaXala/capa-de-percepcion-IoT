#ifndef ULTRASONIC_FORKLIFT_H
#define ULTRASONIC_FORKLIFT_H

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

/**
 * @brief Structure holding filtered distance data for the three ultrasonic sensors.
 */
typedef struct {
    float medians[3];
} sensor_data_t;

/**
 * @brief Handle for the queue used to pass distance data between tasks.
 */
extern QueueHandle_t sensor_queue;

/**
 * @brief Configures ultrasonic GPIOs and launches safety, alarm, and logging tasks.
 */
void start_ultrasonic_tasks();

#endif