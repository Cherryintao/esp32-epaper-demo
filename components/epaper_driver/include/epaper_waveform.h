/**
 * @file epaper_waveform.h
 * @brief SSD1619 墨水屏波形/LUT 数据声明
 */

#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#include <stddef.h>

/** OPM42 全刷波形表 (含命令字节 0x32) */
extern const uint8_t lut_full_opm42[];

/** OPM42 全刷波形表字节数 */
extern const size_t lut_full_opm42_len;

/** OPM42 局刷波形表 (含命令字节 0x32) */
extern const uint8_t lut_part_opm42[];

/** OPM42 局刷波形表字节数 */
extern const size_t lut_part_opm42_len;

#ifdef __cplusplus
}
#endif
