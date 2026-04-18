#include "ultrasonic_forklift.h"
#include "driver/gpio.h"
#include "esp_timer.h"
#include "esp_rom_sys.h"
#include "freertos/semphr.h"
#include <stdio.h>
#include <string.h>

#define VEXT_PIN   GPIO_NUM_36
#define ALARM_PIN  GPIO_NUM_42  
#define SAMPLES    5            
#define THRESHOLD  30.0         


QueueHandle_t sensor_queue = NULL;
SemaphoreHandle_t alarm_semaphore = NULL;

static volatile bool obstacle_present = false;

typedef struct {
    gpio_num_t trig;
    gpio_num_t echo;
    char* name;
} ultrasonic_sensor_t;

static const ultrasonic_sensor_t sensors[3] = {
    {GPIO_NUM_2, GPIO_NUM_3, "Frontal"},
    {GPIO_NUM_4, GPIO_NUM_5, "Izquierdo"},
    {GPIO_NUM_6, GPIO_NUM_7, "Derecho"}
};

/**
 * @brief Measures the distance to an object using an HC-SR04 ultrasonic sensor.
 * * @param trig The GPIO number connected to the Trigger pin.
 * @param echo The GPIO number connected to the Echo pin.
 * @return float The measured distance in centimeters. Returns 450.0 on timeout.
 */
static float get_distance(gpio_num_t trig, gpio_num_t echo) {
    gpio_set_level(trig, 0); 
    esp_rom_delay_us(2);
    gpio_set_level(trig, 1); 
    esp_rom_delay_us(10);
    gpio_set_level(trig, 0);

    int64_t wait_start = esp_timer_get_time();
    
    while (gpio_get_level(echo) == 0) {
        if (esp_timer_get_time() - wait_start > 10000) return 450.0;
    }

    int64_t start = esp_timer_get_time();
    
    while (gpio_get_level(echo) == 1) {
        if (esp_timer_get_time() - start > 26000) break; 
    }
    int64_t end = esp_timer_get_time();

    return (float)(end - start) * 0.0343 / 2.0;
}

/**
 * @brief RTOS task that manages the alarm output on GPIO 42.
 * * @param pvParameters Standard FreeRTOS task parameters.
 * @note Implements a "force cut" feature that stops the alarm immediately 
 * if the obstacle is no longer detected during the 4-second cycle.
 */
void alarm_task(void *pvParameters) {
    while (1) {
        if (xSemaphoreTake(alarm_semaphore, portMAX_DELAY)) {
            gpio_set_level(ALARM_PIN, 1);

            for (int i = 0; i < 400; i++) {
                if (!obstacle_present) {
                    break; 
                }
                vTaskDelay(pdMS_TO_TICKS(10)); 
            }

            gpio_set_level(ALARM_PIN, 0);
            
            vTaskDelay(pdMS_TO_TICKS(100));
        }
    }
}

/**
 * @brief High-priority RTOS task that continuously monitors all three ultrasonic sensors.
 * * @param pvParameters Standard FreeRTOS task parameters.
 * @note Applies a median filter to sensor samples to prevent false triggers and 
 * signals the alarm_task via semaphore if an obstacle is within the THRESHOLD.
 */
void safety_task(void *pvParameters) {
    float buffer[SAMPLES];
    sensor_data_t data_to_send;

    while (1) {
        bool current_obstacle_detected = false;

        for (int s = 0; s < 3; s++) {
            for (int i = 0; i < SAMPLES; i++) {
                buffer[i] = get_distance(sensors[s].trig, sensors[s].echo);
                vTaskDelay(pdMS_TO_TICKS(10));
            }

            for (int i = 0; i < SAMPLES - 1; i++) {
                for (int j = 0; j < SAMPLES - i - 1; j++) {
                    if (buffer[j] > buffer[j + 1]) {
                        float temp = buffer[j]; 
                        buffer[j] = buffer[j + 1]; 
                        buffer[j + 1] = temp;
                    }
                }
            }
            data_to_send.medians[s] = buffer[2]; 

            if (data_to_send.medians[s] < THRESHOLD) {
                current_obstacle_detected = true;
            }
        }

        obstacle_present = current_obstacle_detected;

        if (obstacle_present) {
            xSemaphoreGive(alarm_semaphore);
        }

        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

/**
 * @brief RTOS task that prints sensor data to the serial console.
 * * @param pvParameters Standard FreeRTOS task parameters.
 */
void logging_task(void *pvParameters) {
    sensor_data_t received_data;
    while (1) {
        if (xQueueReceive(sensor_queue, &received_data, portMAX_DELAY)) {
            printf("S1 [%s]: %.1f cm | S2 [%s]: %.1f cm | S3 [%s]: %.1f cm | ALARM: %s\n", 
                    sensors[0].name, received_data.medians[0], 
                    sensors[1].name, received_data.medians[1], 
                    sensors[2].name, received_data.medians[2],
                    obstacle_present ? "ON" : "OFF");
        }
    }
}

/**
 * @brief Initializes GPIOs, RTOS primitives, and launches the ultrasonic and alarm tasks.
 */
void start_ultrasonic_tasks() {
    sensor_queue = xQueueCreate(5, sizeof(sensor_data_t));
    alarm_semaphore = xSemaphoreCreateBinary();

    gpio_set_direction(VEXT_PIN, GPIO_MODE_OUTPUT);
    gpio_set_level(VEXT_PIN, 0); 
    
    gpio_set_direction(ALARM_PIN, GPIO_MODE_OUTPUT);
    gpio_set_level(ALARM_PIN, 0);

    for (int i = 0; i < 3; i++) {
        gpio_set_direction(sensors[i].trig, GPIO_MODE_OUTPUT);
        gpio_set_direction(sensors[i].echo, GPIO_MODE_INPUT);
    }

    xTaskCreate(safety_task, "SafetyTask", 4096, NULL, 10, NULL);
    xTaskCreate(alarm_task, "AlarmTask", 2048, NULL, 11, NULL); 
    xTaskCreate(logging_task, "LogTask", 2048, NULL, 5, NULL);
}