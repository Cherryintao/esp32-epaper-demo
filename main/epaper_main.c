/**
 * @file epaper_main.c
 * @brief 墨水屏 (SSD1619 4.2寸 400x300) 简单示例: 画一个边框+十字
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

    // /* 画一个简单的图案: 边框 + 十字交叉线 */
    int w = 60, h = 60;
    int cx = 100;    // 居中
    int cy = 100;

    for (int x = cx; x < cx + w; x++) {
        epd_set_pixel(epd, x, cy);          // 上边
        epd_set_pixel(epd, x, cy + h - 1);  // 下边
    }
    for (int y = cy; y < cy + h; y++) {
        epd_set_pixel(epd, cx, y);          // 左边
        epd_set_pixel(epd, cx + w - 1, y);  // 右边
    }
    for (int i = 0; i < w; i++) {
        epd_set_pixel(epd, cx + i, cy + i);
        epd_set_pixel(epd, cx + i, cy + h - 1 - i);
    }

    // /* 刷新显示 */
    // ESP_LOGI(TAG, "Displaying...");
    epd_display_full(epd, FILL_BUFFER);

    /* 保持画面, 然后睡眠 */
    vTaskDelay(pdMS_TO_TICKS(5000));
    epd_sleep(epd);

    ESP_LOGI(TAG, "Done");
}
