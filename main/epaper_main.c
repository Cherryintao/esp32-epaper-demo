/**
 * @file epaper_main.c
 * @brief 墨水屏 (SSD1619 4.2寸 400x300) UTF-8 中英文文字显示示例
 *
 * 接线 (当前配置):
 *   EPD CS=GPIO15, DC=GPIO7, RST=GPIO6, BUSY=GPIO16
 *   EPD MOSI=GPIO5, SCLK=GPIO4
 */

#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "driver/spi_master.h"
#include "epaper_driver.h"

enum {
    FILL_BUFFER = 1,
    FILL_BLACK, 
    FILL_WHITE,  
} ;
static const char *TAG = "epaper_main";

void app_main(void)
{
    ESP_LOGI(TAG, "EPaper Demo Start");

    /* 驱动配置 */
    epd_config_t config = {
        .type         = EPD_TYPE_OPM42,
        .spi_host     = SPI2_HOST,
        .pin_cs       = 15,
        .pin_dc       = 7,
        .pin_rst      = 6,
        .pin_busy     = 16,
        .pin_mosi     = 5,
        .pin_sclk     = 4,
        .spi_clock_hz = 4 * 1000 * 1000,
    };

    epd_handle_t epd = NULL;
    if (epd_init(&config, &epd) != ESP_OK) {
        ESP_LOGE(TAG, "Driver init failed");
        return;
    }

    /* 初始化全刷 + 清屏 */
    epd_init_full(epd);
    epd_clear_buffer(epd);
    epd_display_full(epd, FILL_WHITE);

    /* UTF-8 source strings: coordinates are the text's top-left corner. */
    ESP_ERROR_CHECK(epd_draw_text(epd, 16, 16, "你好，墨水屏！", 2));
    ESP_ERROR_CHECK(epd_draw_text(epd, 16, 64, "ESP32-S3 Hello World!", 1));
    ESP_ERROR_CHECK(epd_draw_text(epd, 16, 96, "数字：0123456789", 1));
    ESP_ERROR_CHECK(epd_draw_text(epd, 16, 128, "中文 English 123 混排", 1));
    ESP_ERROR_CHECK(epd_draw_text(epd, 16, 168, "第一行：全屏刷新\n第二行：文字显示成功", 1));
    ESP_ERROR_CHECK(epd_draw_text(epd, 16, 228, "ABC 123", 2));
    ESP_ERROR_CHECK(epd_display_full(epd, FILL_BUFFER));

    /* 保持画面, 然后睡眠 */
    vTaskDelay(pdMS_TO_TICKS(5000));
    epd_sleep(epd);

    ESP_LOGI(TAG, "Done");
}
