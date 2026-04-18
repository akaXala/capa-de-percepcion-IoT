#include "oled_forklift.h"
#include <string.h>
#include <stdio.h>
#include "driver/i2c.h"
#include "driver/gpio.h"

#define I2C_PORT    I2C_NUM_0
#define SDA_OLED    17
#define SCL_OLED    18
#define RST_OLED    21
#define VEXT_CTRL   36   
#define OLED_ADDR   0x3C

QueueHandle_t oled_display_queue = NULL;

const uint8_t font5x7[][5] = {
    [' '-32]={0x00, 0x00, 0x00, 0x00, 0x00}, ['!'-32]={0x00, 0x00, 0x5F, 0x00, 0x00}, 
    [':'-32]={0x00, 0x36, 0x36, 0x00, 0x00}, ['?'-32]={0x02, 0x01, 0x51, 0x09, 0x06}, 
    ['0'-32]={0x3E, 0x51, 0x49, 0x45, 0x3E}, ['1'-32]={0x00, 0x42, 0x7F, 0x40, 0x00},
    ['2'-32]={0x42, 0x61, 0x51, 0x49, 0x46}, ['3'-32]={0x21, 0x41, 0x45, 0x4B, 0x31},
    ['4'-32]={0x18, 0x14, 0x12, 0x7F, 0x10}, ['5'-32]={0x27, 0x45, 0x45, 0x45, 0x39},
    ['6'-32]={0x3C, 0x4A, 0x49, 0x49, 0x30}, ['7'-32]={0x01, 0x71, 0x09, 0x05, 0x03},
    ['8'-32]={0x36, 0x49, 0x49, 0x49, 0x36}, ['9'-32]={0x06, 0x49, 0x49, 0x29, 0x1E},
    ['A'-32]={0x7E, 0x11, 0x11, 0x11, 0x7E}, ['B'-32]={0x7F, 0x49, 0x49, 0x49, 0x36},
    ['C'-32]={0x3E, 0x41, 0x41, 0x41, 0x22}, ['D'-32]={0x7F, 0x41, 0x41, 0x22, 0x1C},
    ['E'-32]={0x7F, 0x49, 0x49, 0x49, 0x41}, ['F'-32]={0x7F, 0x09, 0x09, 0x09, 0x01},
    ['G'-32]={0x3E, 0x41, 0x49, 0x49, 0x3A}, ['H'-32]={0x7F, 0x08, 0x08, 0x08, 0x7F},
    ['I'-32]={0x00, 0x41, 0x7F, 0x41, 0x00}, ['J'-32]={0x20, 0x40, 0x41, 0x3F, 0x01},
    ['K'-32]={0x7F, 0x08, 0x14, 0x22, 0x41}, ['L'-32]={0x7F, 0x40, 0x40, 0x40, 0x40},
    ['M'-32]={0x7F, 0x02, 0x0C, 0x02, 0x7F}, ['N'-32]={0x7F, 0x04, 0x08, 0x10, 0x7F},
    ['O'-32]={0x3E, 0x41, 0x41, 0x41, 0x3E}, ['P'-32]={0x7F, 0x09, 0x09, 0x09, 0x06},
    ['Q'-32]={0x3E, 0x41, 0x51, 0x21, 0x5E}, ['R'-32]={0x7F, 0x09, 0x19, 0x29, 0x46},
    ['S'-32]={0x26, 0x49, 0x49, 0x49, 0x32}, ['T'-32]={0x01, 0x01, 0x7F, 0x01, 0x01},
    ['U'-32]={0x3F, 0x40, 0x40, 0x40, 0x3F}, ['V'-32]={0x1F, 0x20, 0x40, 0x20, 0x1F},
    ['W'-32]={0x3F, 0x40, 0x38, 0x40, 0x3F}, ['X'-32]={0x63, 0x14, 0x08, 0x14, 0x63},
    ['Y'-32]={0x03, 0x04, 0x78, 0x04, 0x03}, ['Z'-32]={0x41, 0x51, 0x49, 0x45, 0x43},
    ['e'-32]={0x38, 0x54, 0x54, 0x54, 0x18}, ['h'-32]={0x7F, 0x08, 0x04, 0x04, 0x78},
    ['r'-32]={0x7C, 0x08, 0x04, 0x04, 0x08}, ['s'-32]={0x48, 0x54, 0x54, 0x54, 0x20},
    ['t'-32]={0x04, 0x3F, 0x44, 0x40, 0x20}, ['u'-32]={0x3C, 0x40, 0x40, 0x20, 0x7C}
};

/**
 * @brief Transmits a single command byte to the SSD1306 controller via I2C.
 * * @param cmd The command byte to be executed by the display.
 * @return esp_err_t ESP_OK on success, or an error code from the I2C driver.
 */
static esp_err_t oled_cmd(uint8_t cmd) {
    uint8_t buf[2] = {0x00, cmd};
    return i2c_master_write_to_device(I2C_PORT, OLED_ADDR, buf, 2, pdMS_TO_TICKS(50));
}

/**
 * @brief Transmits graphical pixel data to the SSD1306 GDDRAM.
 * * @param data Pointer to the buffer containing pixel data.
 * @param len The number of bytes to transmit.
 * @return esp_err_t ESP_OK on success, or an error code from the I2C driver.
 */
static esp_err_t oled_data(const uint8_t *data, size_t len) {
    uint8_t buf[129]; 
    buf[0] = 0x40; 
    memcpy(buf + 1, data, len);
    return i2c_master_write_to_device(I2C_PORT, OLED_ADDR, buf, len + 1, pdMS_TO_TICKS(50));
}

/**
 * @brief Clears the entire display by writing zeros to all 8 pages of GDDRAM.
 */
static void oled_clear() {
    for (uint8_t i = 0; i < 8; i++) {
        oled_cmd(0xB0 + i); 
        oled_cmd(0x00); 
        oled_cmd(0x10);
        uint8_t zero[128] = {0}; 
        oled_data(zero, 128);
    }
}

/**
 * @brief Renders a string of text starting at a specific page and column.
 * * @param str The null-terminated string to be displayed.
 * @param page The vertical page index (0-7).
 * @param col The horizontal column index (0-127).
 */
static void oled_print(const char *str, uint8_t page, uint8_t col) {
    oled_cmd(0xB0 + page); 
    oled_cmd(col & 0x0F); 
    oled_cmd(0x10 | ((col >> 4) & 0x0F));
    while (*str) {
        if (*str >= 32 && *str <= 126) {
            oled_data(font5x7[*str - 32], 5);
            uint8_t space = 0x00; 
            oled_data(&space, 1);
        }
        str++;
    }
}

/**
 * @brief Performs hardware power-on, reset, and register configuration for the SSD1306.
 * * @note This sequence includes specific commands to rotate the display 180 degrees.
 */
void oled_init_sequence() {
    gpio_reset_pin(VEXT_CTRL);
    gpio_set_direction(VEXT_CTRL, GPIO_MODE_OUTPUT);
    gpio_set_level(VEXT_CTRL, 0); 
    vTaskDelay(pdMS_TO_TICKS(100));
    
    gpio_reset_pin(RST_OLED);
    gpio_set_direction(RST_OLED, GPIO_MODE_OUTPUT);
    gpio_set_level(RST_OLED, 0);
    vTaskDelay(pdMS_TO_TICKS(100));
    gpio_set_level(RST_OLED, 1);
    vTaskDelay(pdMS_TO_TICKS(100));

    oled_cmd(0xAE); 
    oled_cmd(0xD5); oled_cmd(0x80); 
    oled_cmd(0xA8); oled_cmd(0x3F); 
    oled_cmd(0xD3); oled_cmd(0x00); 
    oled_cmd(0x40);                 

    oled_cmd(0xA1); 
    oled_cmd(0xC8); 
    
    oled_cmd(0xDA); oled_cmd(0x12); 
    oled_cmd(0x81); oled_cmd(0xCF); 
    oled_cmd(0xD9); oled_cmd(0xF1); 
    oled_cmd(0xDB); oled_cmd(0x40); 
    oled_cmd(0xA4);                 
    oled_cmd(0xA6);                 
    oled_cmd(0x8D); oled_cmd(0x14); 
    oled_cmd(0x20); oled_cmd(0x02); 
    
    oled_cmd(0xAF); 
    oled_clear();
}

/**
 * @brief RTOS Task that initializes I2C and updates the display based on incoming RFID data.
 * * @param pvParameters Standard FreeRTOS task parameters (unused).
 */
void oled_task(void *pvParameters) {
    oled_data_t received_data;
    i2c_config_t i2c_conf = { 
        .mode = I2C_MODE_MASTER, 
        .sda_io_num = SDA_OLED, 
        .scl_io_num = SCL_OLED, 
        .sda_pullup_en = 1, 
        .scl_pullup_en = 1, 
        .master.clk_speed = 100000 
    };
    i2c_param_config(I2C_PORT, &i2c_conf);
    i2c_driver_install(I2C_PORT, I2C_MODE_MASTER, 0, 0, 0);

    oled_init_sequence();
    oled_print("READY", 3, 45);

    while (1) {
        if (xQueueReceive(oled_display_queue, &received_data, portMAX_DELAY)) {
            oled_clear();
            char l1[32], l2[32];
            sprintf(l1, "ID:%02X%02X%02X%02X", 
                    received_data.uid[0], received_data.uid[1], 
                    received_data.uid[2], received_data.uid[3]);
            sprintf(l2, "Auth:%s", received_data.authorized ? "YES" : "NO");
            
            oled_print(l1, 2, 5);
            oled_print(l2, 5, 5);
            
            vTaskDelay(pdMS_TO_TICKS(3000));
            oled_clear();
            oled_print("SEARCHING...", 3, 25);
        }
    }
}

/**
 * @brief Creates the display message queue and launches the OLED handling task.
 */
void start_oled_task() {
    if (oled_display_queue == NULL) {
        oled_display_queue = xQueueCreate(5, sizeof(oled_data_t));
    }
    xTaskCreate(oled_task, "oled_task", 4096, NULL, 5, NULL);
}