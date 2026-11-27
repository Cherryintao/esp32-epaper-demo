/**
 * @file epaper_driver.c
 * @brief ESP-IDF 墨水屏驱动实现 (SSD1619 4.2寸 400x300)
 *
 * 从 EPaperDrive (HalfSweet) 移植
 * 原库: https://github.com/HalfSweetStudio/EPaperDrive
 *
 * 移植说明:
 *   Arduino -> ESP-IDF 对照:
 *     digitalWrite()       -> gpio_set_level()
 *     digitalRead()        -> gpio_get_level()
 *     pinMode()            -> gpio_config()
 *     delay()              -> vTaskDelay(pdMS_TO_TICKS())
 *     SPI.transfer()       -> spi_device_transmit()
 *     millis()             -> esp_timer_get_time() / 1000
 */

#include "epaper_driver.h"
#include "epaper_waveform.h"

#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_timer.h"

static const char *TAG = "epaper";

/** 帧缓冲大小: 400 * 300 / 8 = 15000 字节 */
#define EPD_BUFFER_SIZE (EPD_WIDTH * EPD_HEIGHT / 8)

/** 驱动内部结构体 */
struct epd_driver_t {
    epd_type_t      type;
    spi_device_handle_t spi;
    int             pin_cs;
    int             pin_dc;
    int             pin_rst;
    int             pin_busy;
    int             x_dot;   // X 方向分辨率
    int             y_dot;   // Y 方向分辨率
    uint8_t        *buffer;  // 帧缓冲
    bool            initialized;
};

// ==================== 前向声明 ====================

static bool read_busy(epd_handle_t handle);
static bool read_busy_long(epd_handle_t handle);

// ==================== 底层 SPI & GPIO 操作 ====================

/** 写一个字节到 SPI */
static inline void spi_write_byte(epd_handle_t handle, uint8_t data)
{
    spi_transaction_t t = {
        .length = 8,
        .tx_buffer = &data,
        .rx_buffer = NULL,
    };
    spi_device_transmit(handle->spi, &t);
}

/** 写命令 (DC=L) */
static void write_cmd(epd_handle_t handle, uint8_t cmd)
{
    gpio_set_level(handle->pin_dc, 0);
    gpio_set_level(handle->pin_cs, 0);
    spi_write_byte(handle, cmd);
    gpio_set_level(handle->pin_cs, 1);
}

/** 写数据 (DC=H) */
static void write_data(epd_handle_t handle, uint8_t data)
{
    gpio_set_level(handle->pin_dc, 1);
    gpio_set_level(handle->pin_cs, 0);
    spi_write_byte(handle, data);
    gpio_set_level(handle->pin_cs, 1);
}

/** 写一个命令 + 一个数据 */
static void write_cmd_p1(epd_handle_t handle, uint8_t cmd, uint8_t para)
{
    gpio_set_level(handle->pin_cs, 0);
    gpio_set_level(handle->pin_dc, 0);
    spi_write_byte(handle, cmd);
    gpio_set_level(handle->pin_dc, 1);
    spi_write_byte(handle, para);
    gpio_set_level(handle->pin_cs, 1);
}

/** 写命令 + 数据块 (首字节为命令, 后续为数据) */
static void write_cmd_data(epd_handle_t handle, const uint8_t *value, uint8_t datalen)
{
    if (datalen < 2) return;
    read_busy(handle);  // 部分芯片需要等待

    gpio_set_level(handle->pin_cs, 0);
    gpio_set_level(handle->pin_dc, 0);
    spi_write_byte(handle, value[0]);  // 命令
    gpio_set_level(handle->pin_dc, 1);
    for (uint8_t i = 1; i < datalen; i++) {
        spi_write_byte(handle, value[i]);  // 数据
    }
    read_busy(handle);
    gpio_set_level(handle->pin_cs, 1);
}

// ==================== Busy 检测 ====================

/**
 * @brief 等待 BUSY 信号
 *
 * OPM42/DKE42_3COLOR: BUSY=1 表示忙, BUSY=0 表示空闲
 *
 * 使用 vTaskDelay(1) 实现 ~10ms 延时 (受 tick=100Hz 影响), 同时让出 CPU.
 * vTaskDelay 会自动喂 Task WDT, 避免超时崩溃。
 */
static bool read_busy(epd_handle_t handle)
{
    for (int i = 0; i < 20; i++) {
        if (gpio_get_level(handle->pin_busy) == 0) {  // BUSY=0 = 空闲
            return true;
        }
        vTaskDelay(1);  // ~10ms, 同时让出 CPU 并喂狗
    }
    ESP_LOGW(TAG, "ReadBusy timeout (200ms)");
    return false;
}

/** 等待 BUSY 信号 (最大 4000ms) */
static bool read_busy_long(epd_handle_t handle)
{
    for (int i = 0; i < 400; i++) {
        if (gpio_get_level(handle->pin_busy) == 0) {  // BUSY=0 = 空闲
            return true;
        }
        vTaskDelay(1);  // ~10ms
    }
    ESP_LOGW(TAG, "ReadBusy_long timeout (4000ms)");
    return false;
}

// ==================== RAM 操作 ====================

/** 设置 RAM 区域 (SSD1619 系) */
static void set_ram_area(epd_handle_t handle,
                         uint16_t xstart, uint16_t xend,
                         uint8_t ystart, uint8_t ystart1,
                         uint8_t yend, uint8_t yend1)
{
    uint8_t ram_x[3] = {0x44, (uint8_t)(xstart / 8), (uint8_t)(xend / 8)};
    uint8_t ram_y[5] = {0x45, ystart, ystart1, yend, yend1};
    write_cmd_data(handle, ram_x, 3);
    write_cmd_data(handle, ram_y, 5);
}

/** 设置 RAM 指针 (SSD1619 系) */
static void set_ram_pointer(epd_handle_t handle,
                            uint16_t addr_x,
                            uint8_t addr_y, uint8_t addr_y1)
{
    uint8_t ptr_x[2] = {0x4e, (uint8_t)addr_x};
    uint8_t ptr_y[3] = {0x4f, addr_y, addr_y1};
    write_cmd_data(handle, ptr_x, 2);
    write_cmd_data(handle, ptr_y, 3);
}

/** 向 RAM 写图像数据 (黑白, 命令 0x24) */
static void write_disp_ram(epd_handle_t handle,
                           unsigned int xsize, unsigned int ysize,
                           const uint8_t *dispbuff, unsigned int offset,
                           uint8_t label)
{
    read_busy(handle);
    write_cmd(handle, 0x24);  // 写黑白数据到 RAM

    gpio_set_level(handle->pin_cs, 0);
    gpio_set_level(handle->pin_dc, 1);

    if (label != 1) {
        // 全屏填充 (0x00=白, 0xff=黑)
        for (unsigned int i = 0; i < ysize; i++) {
            for (unsigned int j = 0; j < xsize; j++) {
                spi_write_byte(handle, label);
            }
        }
    } else {
        // 使用帧缓冲
        dispbuff += offset;
        for (unsigned int i = 0; i < ysize; i++) {
            for (unsigned int j = 0; j < xsize; j++) {
                spi_write_byte(handle, *dispbuff);
                dispbuff++;
            }
            dispbuff += (handle->x_dot / 8) - xsize;
        }
    }
    gpio_set_level(handle->pin_cs, 1);
}

/** 向 RAM 写图像数据 (红色/旧数据, 命令 0x26) */
static void write_disp_ram_red(epd_handle_t handle,
                               unsigned int xsize, unsigned int ysize,
                               const uint8_t *dispbuff, unsigned int offset,
                               uint8_t label)
{
    write_cmd(handle, 0x26);  // 写红色数据到 RAM

    gpio_set_level(handle->pin_cs, 0);
    gpio_set_level(handle->pin_dc, 1);

    if (label != 1) {
        for (unsigned int i = 0; i < ysize; i++) {
            for (unsigned int j = 0; j < xsize; j++) {
                spi_write_byte(handle, label);
            }
        }
    } else {
        dispbuff += offset;
        for (unsigned int i = 0; i < ysize; i++) {
            for (unsigned int j = 0; j < xsize; j++) {
                spi_write_byte(handle, ~(*dispbuff));  // 取反
                dispbuff++;
            }
            dispbuff += (handle->x_dot / 8) - xsize;
        }
    }
    gpio_set_level(handle->pin_cs, 1);
}

/** 向 RAM 写旧数据 (命令 0x26, 用于局刷保留 OLD 数据) */
static void write_disp_ram_old(epd_handle_t handle,
                               unsigned int xsize, unsigned int ysize,
                               const uint8_t *dispbuff, unsigned int offset,
                               uint8_t label)
{
    read_busy(handle);
    write_cmd(handle, 0x26);

    gpio_set_level(handle->pin_cs, 0);
    gpio_set_level(handle->pin_dc, 1);

    if (label != 1) {
        for (unsigned int i = 0; i < ysize; i++) {
            for (unsigned int j = 0; j < xsize; j++) {
                spi_write_byte(handle, label);
            }
        }
    } else {
        dispbuff += offset;
        for (unsigned int i = 0; i < ysize; i++) {
            for (unsigned int j = 0; j < xsize; j++) {
                spi_write_byte(handle, *dispbuff);
                dispbuff++;
            }
            dispbuff += (handle->x_dot / 8) - xsize;
        }
    }
    read_busy_long(handle);
    gpio_set_level(handle->pin_cs, 1);
}

// ==================== 初始化序列 ====================

/** 硬件复位 */
esp_err_t epd_reset(epd_handle_t handle)
{
    if (!handle) return ESP_ERR_INVALID_ARG;
    gpio_set_level(handle->pin_rst, 0);
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_level(handle->pin_rst, 1);
    vTaskDelay(pdMS_TO_TICKS(10));
    return ESP_OK;
}

/** SSD1619 初始化 (OPM42 / DKE42_3COLOR) */
static void epd_init_ssd1619(epd_handle_t handle)
{
    /* 0x74, 0x7E - 模拟/数字设置 */
    write_cmd_p1(handle, 0x74, 0x54);
    write_cmd_p1(handle, 0x7E, 0x3B);

    /* 驱动输出控制: MUX=300 (0x12B) */
    write_cmd(handle, 0x01);
    write_data(handle, 0x2B);  // Y 低字节
    write_data(handle, 0x01);  // Y 高字节
    write_data(handle, 0x00);

    /* 软启动设置 */
    write_cmd(handle, 0x0C);
    write_data(handle, 0x8B);
    write_data(handle, 0x9C);
    write_data(handle, 0xD6);
    write_data(handle, 0x0F);

    /* 行扫描/门驱动 */
    write_cmd_p1(handle, 0x3A, 0x21);  // 虚行
    write_cmd_p1(handle, 0x3B, 0x06);  // 门时间
    write_cmd_p1(handle, 0x3C, 0x03);  // 边框

    /* 数据扫描模式: Y递减, X递增 */
    write_cmd_p1(handle, 0x11, 0x01);

    /* VCOM */
    write_cmd_p1(handle, 0x2C, 0x00);

    /* 温度传感器 */
    write_cmd(handle, 0x37);
    write_data(handle, 0x00);
    write_data(handle, 0x00);
    write_data(handle, 0x00);
    write_data(handle, 0x00);
    write_data(handle, 0x80);

    /* 显示更新控制 */
    write_cmd_p1(handle, 0x21, 0x40);
    write_cmd_p1(handle, 0x22, 0xC7);
}

// ==================== 刷屏函数 ====================

/** 全刷更新 */
static void epd_update_full(epd_handle_t handle)
{
    if (handle->type == EPD_TYPE_DKE42_3COLOR) {
        write_cmd_p1(handle, 0x22, 0xC7);
        write_cmd(handle, 0x20);
    } else {
        // OPM42
        write_cmd(handle, 0x20);
    }
}

/** 局刷更新 */
static void epd_update_partial(epd_handle_t handle)
{
    if (handle->type == EPD_TYPE_DKE42_3COLOR) {
        write_cmd_p1(handle, 0x22, 0xFF);
        write_cmd(handle, 0x20);
    } else {
        write_cmd(handle, 0x20);
    }
}

// ==================== 公共 API ====================

esp_err_t epd_init(const epd_config_t *config, epd_handle_t *out_handle)
{
    if (!config || !out_handle) return ESP_ERR_INVALID_ARG;

    epd_handle_t handle = calloc(1, sizeof(struct epd_driver_t));
    if (!handle) return ESP_ERR_NO_MEM;

    handle->type  = config->type;
    handle->pin_cs   = config->pin_cs;
    handle->pin_dc   = config->pin_dc;
    handle->pin_rst  = config->pin_rst;
    handle->pin_busy = config->pin_busy;

    // 分辨率设置
    handle->x_dot = EPD_WIDTH;
    handle->y_dot = EPD_HEIGHT;

    // 分配帧缓冲
    handle->buffer = calloc(1, EPD_BUFFER_SIZE);
    if (!handle->buffer) {
        free(handle);
        return ESP_ERR_NO_MEM;
    }
    // 初始化为全白 (0xFF)
    memset(handle->buffer, 0xFF, EPD_BUFFER_SIZE);

    // ---- 1. 配置 GPIO ----
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << config->pin_cs)
                      | (1ULL << config->pin_dc)
                      | (1ULL << config->pin_rst)
                      | (1ULL << config->pin_mosi)
                      | (1ULL << config->pin_sclk),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&io_conf);

    gpio_config_t busy_conf = {
        .pin_bit_mask = (1ULL << config->pin_busy),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&busy_conf);

    // 初始电平
    gpio_set_level(config->pin_cs, 1);
    gpio_set_level(config->pin_rst, 1);

    // ---- 2. 配置 SPI ----
    spi_bus_config_t bus_cfg = {
        .mosi_io_num = config->pin_mosi,
        .miso_io_num = -1,
        .sclk_io_num = config->pin_sclk,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = 4096,
    };
    esp_err_t ret = spi_bus_initialize(config->spi_host, &bus_cfg, SPI_DMA_CH_AUTO);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "SPI bus init failed: %s", esp_err_to_name(ret));
        free(handle->buffer);
        free(handle);
        return ret;
    }

    spi_device_interface_config_t dev_cfg = {
        .clock_speed_hz = config->spi_clock_hz ? config->spi_clock_hz : 4 * 1000 * 1000,
        .mode = 0,
        .spics_io_num = -1,  // 软件控制 CS
        .queue_size = 7,
    };
    ret = spi_bus_add_device(config->spi_host, &dev_cfg, &handle->spi);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "SPI device add failed: %s", esp_err_to_name(ret));
        spi_bus_free(config->spi_host);
        free(handle->buffer);
        free(handle);
        return ret;
    }

    handle->initialized = true;
    *out_handle = handle;

    ESP_LOGI(TAG, "EPaper driver initialized (400x300, SPI @ %ld Hz)",
             (long)dev_cfg.clock_speed_hz);
    return ESP_OK;
}

esp_err_t epd_deinit(epd_handle_t handle)
{
    if (!handle) return ESP_ERR_INVALID_ARG;

    if (handle->spi) {
        spi_bus_remove_device(handle->spi);
    }
    if (handle->buffer) {
        free(handle->buffer);
    }
    free(handle);
    return ESP_OK;
}

esp_err_t epd_init_full(epd_handle_t handle)
{
    if (!handle || !handle->initialized) return ESP_ERR_INVALID_STATE;

    ESP_LOGI(TAG, "Full refresh init");
    epd_reset(handle);
    epd_init_ssd1619(handle);

    // 写入全刷波形表
    write_cmd_data(handle, lut_full_opm42, lut_full_opm42_len);

    return ESP_OK;
}

esp_err_t epd_init_partial(epd_handle_t handle)
{
    if (!handle || !handle->initialized) return ESP_ERR_INVALID_STATE;

    ESP_LOGI(TAG, "Partial refresh init");
    epd_reset(handle);
    epd_init_ssd1619(handle);

    // 改为局刷模式
    write_cmd_p1(handle, 0x21, 0x00);

    // 写入局刷波形表
    write_cmd_data(handle, lut_part_opm42, lut_part_opm42_len);

    return ESP_OK;
}

void epd_clear_buffer(epd_handle_t handle)
{
    if (!handle || !handle->buffer) return;
    memset(handle->buffer, 0xFF, EPD_BUFFER_SIZE);
}

/* Rotate logical coordinates 180 degrees, then apply the panel RAM X mirror.
 * Keep pixel write/erase/read on the same mapping. */
static void pixel_to_ram(epd_handle_t handle, int *x, int *y)
{
    *x = handle->x_dot - 1 - *x;
    *y = handle->y_dot - 1 - *y;
    *x = handle->x_dot - 1 - *x;
}

void epd_set_pixel(epd_handle_t handle, int x, int y)
{
    if (!handle || !handle->buffer) return;
    if (x < 0 || x >= handle->x_dot || y < 0 || y >= handle->y_dot) return;

    pixel_to_ram(handle, &x, &y);
    const int ram_x = x;
    handle->buffer[ram_x / 8 + y * handle->x_dot / 8] &= ~(0x80 >> (ram_x % 8));
}

void epd_clear_pixel(epd_handle_t handle, int x, int y)
{
    if (!handle || !handle->buffer) return;
    if (x < 0 || x >= handle->x_dot || y < 0 || y >= handle->y_dot) return;

    pixel_to_ram(handle, &x, &y);
    const int ram_x = x;
    handle->buffer[ram_x / 8 + y * handle->x_dot / 8] |= (0x80 >> (ram_x % 8));
}

bool epd_get_pixel(epd_handle_t handle, int x, int y)
{
    if (!handle || !handle->buffer) return false;
    if (x < 0 || x >= handle->x_dot || y < 0 || y >= handle->y_dot) return false;

    pixel_to_ram(handle, &x, &y);
    const int ram_x = x;
    return (handle->buffer[ram_x / 8 + y * handle->x_dot / 8]
            & (0x80 >> (ram_x % 8))) == 0;
}

uint8_t* epd_get_buffer(epd_handle_t handle, size_t *out_size)
{
    if (!handle) return NULL;
    if (out_size) *out_size = EPD_BUFFER_SIZE;
    return handle->buffer;
}

esp_err_t epd_display_full(epd_handle_t handle, uint8_t label)
{
    if (!handle || !handle->initialized) return ESP_ERR_INVALID_STATE;

    ESP_LOGD(TAG, "Display full, label=%d", label);

    unsigned int y_start = 0;
    unsigned int y_end = handle->y_dot - 1;
    unsigned int x_start = 0;
    unsigned int x_end = handle->x_dot - 1;
    unsigned int temp = y_start;

    y_start = handle->y_dot - 1 - y_end;
    y_end = handle->y_dot - 1 - temp;

    set_ram_pointer(handle, x_start / 8, y_end % 256, y_end / 256);
    set_ram_area(handle, x_start, x_end,
                 y_end % 256, y_end / 256,
                 y_start % 256, y_start / 256);

    if (handle->type == EPD_TYPE_DKE42_3COLOR) {
        // 三色屏: 先写红色数据 (全白)
        write_disp_ram_red(handle, handle->x_dot / 8, handle->y_dot,
                          handle->buffer, 0, 2);
    }

    if (label == 2) {
        write_disp_ram(handle, handle->x_dot / 8, handle->y_dot,
                      handle->buffer, 0, 0x00);  // 全黑
    } else if (label == 3) {
        write_disp_ram(handle, handle->x_dot / 8, handle->y_dot,
                      handle->buffer, 0, 0xFF);  // 全白
    } else {
        write_disp_ram(handle, handle->x_dot / 8, handle->y_dot,
                      handle->buffer, 0, 1);  // 帧缓冲
    }

    epd_update_full(handle);

    // 等待刷新完成
    read_busy_long(handle);
    read_busy_long(handle);
    read_busy_long(handle);
    read_busy_long(handle);

    // 写旧数据 (为局刷做准备)
    set_ram_pointer(handle, x_start / 8, y_end % 256, y_end / 256);
    write_disp_ram_old(handle, handle->x_dot / 8, handle->y_dot,
                      handle->buffer, 0, 1);

    ESP_LOGI(TAG, "Full refresh done");
    return ESP_OK;
}

esp_err_t epd_display_partial(epd_handle_t handle,
                              int x_start, int x_end,
                              int y_start, int y_end,
                              uint8_t label)
{
    if (!handle || !handle->initialized) return ESP_ERR_INVALID_STATE;

    if (label < 1 || label > 3 ||
        x_start < 0 || x_end < x_start || x_end >= handle->x_dot ||
        y_start < 0 || y_end < y_start || y_end >= handle->y_dot) {
        return ESP_ERR_INVALID_ARG;
    }

    /* Rotate the logical rectangle before the existing panel RAM conversion. */
    const int rotated_x_start = handle->x_dot - 1 - x_end;
    x_end = handle->x_dot - 1 - x_start;
    x_start = rotated_x_start;
    const int rotated_y_start = handle->y_dot - 1 - y_end;
    y_end = handle->y_dot - 1 - y_start;
    y_start = rotated_y_start;

    /* SSD1619 RAM 以字节为单位写 X；将区域扩展到完整的 8 像素字节。 */
    const int ram_x_start = (handle->x_dot - 1 - x_end) & ~0x07;
    const int ram_x_end = (handle->x_dot - 1 - x_start) | 0x07;
    const unsigned int xsize = (ram_x_end - ram_x_start + 1) / 8;
    const unsigned int ysize = y_end - y_start + 1;
    const unsigned int offset = y_start * (handle->x_dot / 8) + ram_x_start / 8;

    /* label 填充同时更新帧缓冲，使后续局刷的 OLD 数据保持一致。 */
    if (label != 1) {
        const uint8_t fill = (label == 2) ? 0x00 : 0xFF;
        for (int y = y_start; y <= y_end; y++) {
            memset(handle->buffer + y * (handle->x_dot / 8) + ram_x_start / 8,
                   fill, xsize);
        }
    }

    /* 控制器 Y 方向递减；逻辑坐标保持为左上角 (0, 0)。 */
    const int ram_y_start = handle->y_dot - 1 - y_start;
    const int ram_y_end = handle->y_dot - 1 - y_end;
    set_ram_area(handle, ram_x_start, ram_x_end,
                 ram_y_start % 256, ram_y_start / 256,
                 ram_y_end % 256, ram_y_end / 256);
    set_ram_pointer(handle, ram_x_start / 8,
                    ram_y_start % 256, ram_y_start / 256);

    write_disp_ram(handle, xsize, ysize, handle->buffer, offset, 1);

    epd_update_partial(handle);
    read_busy_long(handle);
    read_busy_long(handle);

    // 保存旧数据
    write_disp_ram_old(handle, xsize, ysize, handle->buffer, offset, 1);

    ESP_LOGD(TAG, "Partial refresh done");
    return ESP_OK;
}

esp_err_t epd_set_contrast(epd_handle_t handle, uint8_t vcom)
{
    if (!handle) return ESP_ERR_INVALID_ARG;
    write_cmd_p1(handle, 0x2C, vcom);
    return ESP_OK;
}

esp_err_t epd_sleep(epd_handle_t handle)
{
    if (!handle) return ESP_ERR_INVALID_ARG;

    read_busy_long(handle);
    write_cmd_p1(handle, 0x10, 0x01);  // 睡眠模式

    ESP_LOGI(TAG, "Entered sleep mode");
    return ESP_OK;
}
