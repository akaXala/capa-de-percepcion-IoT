#ifndef IGNITION_MONITOR_H
#define IGNITION_MONITOR_H

#include "driver/gpio.h"

/**
 * @brief Initializes the ignition monitoring hardware and associated RTOS tasks.
 */
void start_ignition_monitoring();

/**
 * @brief Executes logic when an unauthorized ignition signal is detected.
 */
void handle_unauthorized_ignition();

#endif