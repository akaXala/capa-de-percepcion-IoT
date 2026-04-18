#include "ignition_monitor.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "driver/gpio.h"
#include <stdio.h>

#define IGNITION_INPUT_PIN  GPIO_NUM_19
#define DEBOUNCE_MS         200  

static SemaphoreHandle_t ignition_semaphore = NULL;

/**
 * @brief Executes the primary business logic when an unauthorized ignition attempt is confirmed.
 * * @note This function is called by the monitor task, allowing for safe use of blocking 
 * calls like printf or extended logic that cannot be performed in an ISR.
 */
void handle_unauthorized_ignition() {
    printf("\n[SECURITY] Unauthorized Ignition Attempt Detected!\n");
}

/**
 * @brief Interrupt Service Routine (ISR) triggered by a rising edge on the ignition input pin.
 * * @param arg Pointer to arguments passed to the handler (unused).
 * * @note This function is stored in IRAM to ensure high-speed execution regardless of flash 
 * operations. It immediately muzzles the interrupt to prevent mechanical bounce.
 */
static void IRAM_ATTR ignition_isr_handler(void* arg) {
    gpio_intr_disable(IGNITION_INPUT_PIN);

    BaseType_t xHigherPriorityTaskWoken = pdFALSE;
    xSemaphoreGiveFromISR(ignition_semaphore, &xHigherPriorityTaskWoken);
    
    if (xHigherPriorityTaskWoken) {
        portYIELD_FROM_ISR();
    }
}

/**
 * @brief High-priority task that sleeps until signaled by the ignition ISR.
 * * @param pvParameters Standard FreeRTOS task parameters.
 * * @note This task manages the software debounce cooldown by delaying for DEBOUNCE_MS 
 * before re-enabling the hardware interrupt.
 */
void ignition_monitor_task(void* pvParameters) {
    while (1) {
        if (xSemaphoreTake(ignition_semaphore, portMAX_DELAY)) {
            
            handle_unauthorized_ignition();

            vTaskDelay(pdMS_TO_TICKS(DEBOUNCE_MS));

            gpio_intr_enable(IGNITION_INPUT_PIN);
        }
    }
}

/**
 * @brief Initializes the ignition monitoring system.
 * * @note Configures the GPIO for rising edge detection, installs the global ISR service 
 * if necessary, and launches the dedicated monitoring task.
 */
void start_ignition_monitoring() {
    ignition_semaphore = xSemaphoreCreateBinary();

    gpio_config_t io_conf = {
        .intr_type = GPIO_INTR_POSEDGE,
        .mode = GPIO_MODE_INPUT,
        .pin_bit_mask = (1ULL << IGNITION_INPUT_PIN),
        .pull_down_en = 1,                   
        .pull_up_en = 0,
    };
    gpio_config(&io_conf);

    static bool isr_service_installed = false;
    if (!isr_service_installed) {
        gpio_install_isr_service(ESP_INTR_FLAG_IRAM);
        isr_service_installed = true;
    }

    gpio_isr_handler_add(IGNITION_INPUT_PIN, ignition_isr_handler, NULL);

    xTaskCreate(ignition_monitor_task, "IgnitionMonitor", 4096, NULL, 15, NULL);
    
    printf("Ignition Monitoring: Debounced (200ms) on GPIO %d\n", IGNITION_INPUT_PIN);
}