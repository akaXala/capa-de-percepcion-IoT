#ifndef RFID_FORKLIFT_H
#define RFID_FORKLIFT_H

#include <stdint.h>
#include <stdbool.h>

/**
 * @brief Initializes the SPI bus, MFRC522 hardware, and launches RFID-related tasks.
 */
void start_rfid_task();

#endif