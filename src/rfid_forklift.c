#include "rfid_forklift.h"
#include "oled_forklift.h"
#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "esp_rom_sys.h" 
#include <string.h>

#define SECRET_KEY {0xA1, 0xB2, 0xC3, 0xD4, 0xE5, 0xF6}
#define TARGET_SECTOR    4
#define TARGET_BLOCK     (TARGET_SECTOR * 4)

#define RC522_SCK       GPIO_NUM_47
#define RC522_MISO      GPIO_NUM_35
#define RC522_MOSI      GPIO_NUM_33
#define RC522_SDA       GPIO_NUM_34 
#define RC522_RST       GPIO_NUM_26
#define AUTH_OUT_PIN    GPIO_NUM_41

static spi_device_handle_t rfid_spi = NULL;
static TaskHandle_t auth_gate_task_handle = NULL;

/**
 * @brief Writes a single byte to a specific MFRC522 register via SPI.
 * * @param reg The register address to write to.
 * @param val The value to be written to the register.
 */
static void write_reg(uint8_t reg, uint8_t val) {
    uint8_t data[2] = { (reg << 1) & 0x7E, val }; 
    spi_transaction_t t = { .length = 16, .tx_buffer = data }; 
    spi_device_polling_transmit(rfid_spi, &t); 
}

/**
 * @brief Reads a single byte from a specific MFRC522 register via SPI.
 * * @param reg The register address to read from.
 * @return uint8_t The value read from the register.
 */
static uint8_t read_reg(uint8_t reg) {
    uint8_t tx_data[2] = { ((reg << 1) & 0x7E) | 0x80, 0 }; 
    uint8_t rx_data[2] = {0}; 
    spi_transaction_t t = { .length = 16, .tx_buffer = tx_data, .rx_buffer = rx_data }; 
    spi_device_polling_transmit(rfid_spi, &t); 
    return rx_data[1]; 
}

/**
 * @brief Activates the internal antenna of the MFRC522 to generate an RF field.
 */
static void antenna_on() {
    uint8_t tx = read_reg(0x14); 
    if (!(tx & 0x03)) write_reg(0x14, tx | 0x03); 
}

/**
 * @brief Deactivates the internal antenna of the MFRC522 to stop the RF field.
 */
static void antenna_off() {
    uint8_t tx = read_reg(0x14); 
    write_reg(0x14, tx & ~0x03); 
}

/**
 * @brief Utilizes the MFRC522 internal coprocessor to calculate a 16-bit CRC.
 * * @param data Pointer to the input data buffer.
 * @param len Length of the input data.
 * @param out Pointer to a 2-byte buffer where the calculated CRC will be stored.
 */
static void calculate_crc(uint8_t *data, uint8_t len, uint8_t *out) {
    write_reg(0x01, 0x00); 
    write_reg(0x05, 0x04); 
    write_reg(0x0A, 0x80); 
    for (int i = 0; i < len; i++) write_reg(0x09, data[i]);
    write_reg(0x01, 0x03); 
    
    uint8_t n, i = 0xFF;
    while (i--) {
        n = read_reg(0x05);
        if (n & 0x20) break; 
    }
    out[0] = read_reg(0x22); 
    out[1] = read_reg(0x21); 
}

/**
 * @brief Performs a hardware reset and initializes core registers for the MFRC522.
 */
static void rc522_init() {
    gpio_set_level(RC522_RST, 0); 
    vTaskDelay(pdMS_TO_TICKS(10)); 
    gpio_set_level(RC522_RST, 1);
    
    write_reg(0x01, 0x0F); 
    vTaskDelay(pdMS_TO_TICKS(10));
    
    write_reg(0x2A, 0x8D); 
    write_reg(0x2B, 0x3E); 
    write_reg(0x2D, 30);   
    write_reg(0x2C, 0);    
    write_reg(0x15, 0x40); 
    write_reg(0x11, 0x3D); 
    write_reg(0x26, 0x70); 
}

/**
 * @brief Performs MIFARE Classic Mutual Authentication (Key A) on a specified block.
 * * @param block The absolute block number to authenticate.
 * @param key Pointer to the 6-byte authentication key.
 * @param uid Pointer to the 4-byte UID of the card.
 * @return true Authentication successful.
 * @return false Authentication failed.
 */
static bool mfc_auth(uint8_t block, uint8_t *key, uint8_t *uid) {
    write_reg(0x01, 0x00); 
    write_reg(0x0A, 0x80); 
    uint8_t buf[12] = {0x60, block}; 
    memcpy(&buf[2], key, 6);
    memcpy(&buf[8], uid, 4);
    
    for (int i = 0; i < 12; i++) write_reg(0x09, buf[i]);
    write_reg(0x01, 0x0E); 
    vTaskDelay(pdMS_TO_TICKS(25)); 
    
    return (read_reg(0x08) & 0x08);
}

/**
 * @brief Executes the request, anticollision, and selection sequence for a card.
 * * @param uid Pointer to a buffer where the 4-byte UID will be stored.
 * @return true A card was successfully detected and selected.
 * @return false No card detected or selection failed.
 */
static bool poll_card(uint8_t *uid) {
    antenna_on();
    write_reg(0x01, 0x00); write_reg(0x0A, 0x80); write_reg(0x09, 0x52); 
    write_reg(0x01, 0x0C); write_reg(0x0D, 0x87); esp_rom_delay_us(2000); 
    if (!(read_reg(0x04) & 0x20)) { antenna_off(); return false; } 

    write_reg(0x0A, 0x80); write_reg(0x09, 0x93); write_reg(0x09, 0x20); 
    write_reg(0x01, 0x0C); write_reg(0x0D, 0x80); esp_rom_delay_us(2000);
    
    uint8_t raw[5]; 
    for (int i = 0; i < 5; i++) raw[i] = read_reg(0x09);
    
    if ((raw[0] ^ raw[1] ^ raw[2] ^ raw[3]) != raw[4]) { antenna_off(); return false; }

    uint8_t sel[9] = {0x93, 0x70}; 
    memcpy(&sel[2], raw, 5);
    calculate_crc(sel, 7, &sel[7]);
    
    write_reg(0x01, 0x00); write_reg(0x0A, 0x80);
    for (int i = 0; i < 9; i++) write_reg(0x09, sel[i]);
    write_reg(0x01, 0x0C); write_reg(0x0D, 0x80); esp_rom_delay_us(2000);

    if (read_reg(0x0A) == 0) { antenna_off(); return false; } 
    memcpy(uid, raw, 4); 
    return true;
}

/**
 * @brief RTOS Task that manages a re-triggerable 10-second high pulse on GPIO 41.
 * * @param pvParameters Standard FreeRTOS task parameters.
 */
void auth_gate_task(void *pvParameters) {
    uint32_t current_wait = portMAX_DELAY;
    gpio_set_direction(AUTH_OUT_PIN, GPIO_MODE_OUTPUT);
    gpio_set_level(AUTH_OUT_PIN, 0);

    while (1) {
        if (xTaskNotifyWait(0, 0, NULL, current_wait)) {
            gpio_set_level(AUTH_OUT_PIN, 1);
            current_wait = pdMS_TO_TICKS(10000); 
        } else {
            gpio_set_level(AUTH_OUT_PIN, 0);
            current_wait = portMAX_DELAY; 
        }
    }
}

/**
 * @brief Main RFID logic task. Handles SPI initialization and the continuous polling loop.
 * * @param pvParameters Standard FreeRTOS task parameters.
 */
void rfid_task(void *pvParameters) {
    spi_bus_config_t bcfg = { 
        .miso_io_num = RC522_MISO, 
        .mosi_io_num = RC522_MOSI, 
        .sclk_io_num = RC522_SCK, 
        .quadwp_io_num = -1, .quadhd_io_num = -1 
    };
    spi_device_interface_config_t dcfg = { 
        .clock_speed_hz = 1000000, 
        .mode = 0, 
        .spics_io_num = RC522_SDA, 
        .queue_size = 7 
    };
    
    spi_bus_initialize(SPI2_HOST, &bcfg, SPI_DMA_CH_AUTO); 
    spi_bus_add_device(SPI2_HOST, &dcfg, &rfid_spi); 
    
    gpio_set_direction(RC522_RST, GPIO_MODE_OUTPUT); 
    rc522_init();

    uint8_t key[6] = SECRET_KEY; 
    uint8_t uid[4];
    
    while (1) {
        if (poll_card(uid)) {
            oled_data_t msg; 
            msg.uid_len = 4;
            memcpy(msg.uid, uid, 4);
            
            msg.authorized = mfc_auth(TARGET_BLOCK, key, uid); 

            if (msg.authorized) {
                if (auth_gate_task_handle != NULL) {
                    xTaskNotifyGive(auth_gate_task_handle);
                }
            }

            write_reg(0x08, read_reg(0x08) & ~0x08); 
            antenna_off();

            if (oled_display_queue) {
                xQueueSend(oled_display_queue, &msg, 0);
            }
            
            vTaskDelay(pdMS_TO_TICKS(3000));
        }
        vTaskDelay(pdMS_TO_TICKS(200)); 
    }
}

/**
 * @brief Initializes and launches the RFID-related FreeRTOS tasks.
 */
void start_rfid_task() { 
    xTaskCreate(auth_gate_task, "AuthGate", 2048, NULL, 12, &auth_gate_task_handle);
    xTaskCreate(rfid_task, "rfid_task", 4096, NULL, 5, NULL); 
}