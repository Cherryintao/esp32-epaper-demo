/**
 * @file epaper_driver.h
 * @brief ESP-IDF 墨水屏驱动 (SSD1619 4.2寸 400x300)
 *
 * 从 EPaperDrive (HalfSweet) 移植到 ESP-IDF
 * 原 Arduino 库: https://github.com/HalfSweetStudio/EPaperDrive
 */

#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/** 屏幕分辨率 */
#define EPD_WIDTH   400
#define EPD_HEIGHT  300

/** 屏幕类型枚举 */
typedef enum {
    EPD_TYPE_OPM42       = 2,   // SSD1619 4.2寸 黑白
    EPD_TYPE_DKE42_3COLOR = 6,  // SSD1619 4.2寸 三色(黑白红)
} epd_type_t;

/** 驱动配置结构体 */
typedef struct {
    epd_type_t type;         // 屏幕型号
    uint8_t    spi_host;     // SPI 主机 (SPI2_HOST 或 SPI3_HOST)
    int        pin_cs;       // 片选 GPIO
    int        pin_dc;       // 数据/命令 GPIO
    int        pin_rst;      // 复位 GPIO
    int        pin_busy;     // 忙检测 GPIO
    int        pin_mosi;     // MOSI GPIO
    int        pin_sclk;     // SCLK GPIO
    uint32_t   spi_clock_hz; // SPI 时钟频率 (推荐 2-4MHz)
} epd_config_t;

/** 驱动句柄 */
typedef struct epd_driver_t* epd_handle_t;

/**
 * @brief 初始化墨水屏驱动
 *
 * @param config 驱动配置
 * @param out_handle 输出驱动句柄
 * @return esp_err_t ESP_OK 成功
 */
esp_err_t epd_init(const epd_config_t *config, epd_handle_t *out_handle);

/**
 * @brief 释放驱动资源
 *
 * @param handle 驱动句柄
 * @return esp_err_t
 */
esp_err_t epd_deinit(epd_handle_t handle);

/**
 * @brief 全刷初始化 (使用全刷波形)
 *
 * @param handle 驱动句柄
 * @return esp_err_t
 */
esp_err_t epd_init_full(epd_handle_t handle);

/**
 * @brief 局刷初始化 (使用局刷波形, 刷新更快但残影多)
 *
 * @param handle 驱动句柄
 * @return esp_err_t
 */
esp_err_t epd_init_partial(epd_handle_t handle);

/**
 * @brief 清空帧缓冲 (全部设为白色)
 *
 * @param handle 驱动句柄
 */
void epd_clear_buffer(epd_handle_t handle);

/**
 * @brief 设置单个像素 (黑色)
 *
 * @param handle 驱动句柄
 * @param x X 坐标 (0~399)
 * @param y Y 坐标 (0~299)
 */
void epd_set_pixel(epd_handle_t handle, int x, int y);

/**
 * @brief 清除单个像素 (白色)
 *
 * @param handle 驱动句柄
 * @param x X 坐标
 * @param y Y 坐标
 */
void epd_clear_pixel(epd_handle_t handle, int x, int y);

/**
 * @brief Draw UTF-8 text onto the buffer; call epd_display_full to refresh.
 * ASCII is 8x16, Chinese is 16x16. Scale: 1..4. Black, transparent background.
 * Supports newlines and wrapping at the right edge, back to the starting X.
 * Covers U+0020..007E, U+3000..303F, U+4E00..9FFF, U+FF00..FFEF.
 * Unsupported or invalid characters use '?'. Bottom overflow returns
 * ESP_ERR_INVALID_SIZE; previously drawn characters remain in the buffer.
 */
esp_err_t epd_draw_text(epd_handle_t handle, int x, int y, const char *text, uint8_t scale);

/**
 * @brief 获取像素状态
 *
 * @param handle 驱动句柄
 * @param x X 坐标
 * @param y Y 坐标
 * @return true 黑色, false 白色
 */
bool epd_get_pixel(epd_handle_t handle, int x, int y);

/**
 * @brief 获取帧缓冲指针 (供外部直接操作)
 *
 * @param handle 驱动句柄
 * @param out_size 输出缓冲大小 (字节)
 * @return uint8_t* 帧缓冲指针
 */
uint8_t* epd_get_buffer(epd_handle_t handle, size_t *out_size);

/**
 * @brief 全屏刷新 (将帧缓冲内容刷到屏幕)
 *
 * @param handle 驱动句柄
 * @param label 刷屏方式: 1=使用帧缓冲, 2=全黑, 3=全白
 * @return esp_err_t
 */
esp_err_t epd_display_full(epd_handle_t handle, uint8_t label);

/**
 * @brief 局部刷新 (将指定区域的帧缓冲内容刷到屏幕)
 *
 * @param handle 驱动句柄
 * @param x_start 区域起始 X（包含）
 * @param x_end   区域结束 X（包含）；X 区域会自动扩展到 8 像素边界
 * @param y_start 区域起始 Y（包含）
 * @param y_end   区域结束 Y（包含）
 * @param label   刷屏方式: 1=使用帧缓冲, 2=全黑, 3=全白
 * @return esp_err_t
 */
esp_err_t epd_display_partial(epd_handle_t handle,
                              int x_start, int x_end,
                              int y_start, int y_end,
                              uint8_t label);

/**
 * @brief 设置 VCOM 对比度 (仅 OPM42 有效)
 *
 * @param handle 驱动句柄
 * @param vcom VCOM 值
 * @return esp_err_t
 */
esp_err_t epd_set_contrast(epd_handle_t handle, uint8_t vcom);

/**
 * @brief 进入深度睡眠 (低功耗)
 *
 * @param handle 驱动句柄
 * @return esp_err_t
 */
esp_err_t epd_sleep(epd_handle_t handle);

/**
 * @brief 硬件复位
 *
 * @param handle 驱动句柄
 * @return esp_err_t
 */
esp_err_t epd_reset(epd_handle_t handle);

#ifdef __cplusplus
}
#endif
