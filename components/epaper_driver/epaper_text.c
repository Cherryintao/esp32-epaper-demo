#include "epaper_driver.h"
#include <stddef.h>

extern const uint8_t font16_start[] asm("_binary_font16_bin_start");
extern const uint8_t font16_end[] asm("_binary_font16_bin_end");

/* The binary uses 16 rows, two bytes per row, MSB first. */
static size_t glyph_index(uint32_t cp)
{
    if (cp >= 0x20 && cp <= 0x7e) return cp - 0x20;
    if (cp >= 0x3000 && cp <= 0x303f) return 95 + cp - 0x3000;
    if (cp >= 0x4e00 && cp <= 0x9fff) return 95 + 64 + cp - 0x4e00;
    if (cp >= 0xff00 && cp <= 0xffef) return 95 + 64 + 20992 + cp - 0xff00;
    return '?' - 0x20;
}

/* Reject truncated, overlong, surrogate and out-of-range sequences safely. */
static uint32_t next_codepoint(const unsigned char **cursor)
{
    const unsigned char *p = *cursor;
    uint32_t cp;
    unsigned length;
    if (*p < 0x80) { *cursor = p + 1; return *p; }
    if (*p >= 0xc2 && *p <= 0xdf) { length = 2; cp = *p & 0x1f; }
    else if (*p >= 0xe0 && *p <= 0xef) { length = 3; cp = *p & 0x0f; }
    else if (*p >= 0xf0 && *p <= 0xf4) { length = 4; cp = *p & 7; }
    else { *cursor = p + 1; return '?'; }
    for (unsigned i = 1; i < length; i++) {
        if ((p[i] & 0xc0) != 0x80) { *cursor = p + 1; return '?'; }
        cp = (cp << 6) | (p[i] & 0x3f);
    }
    *cursor = p + length;
    if ((length == 2 && cp < 0x80) || (length == 3 && cp < 0x800) ||
        (length == 4 && cp < 0x10000) || (cp >= 0xd800 && cp <= 0xdfff) || cp > 0x10ffff) return '?';
    return cp;
}

esp_err_t epd_draw_text(epd_handle_t handle, int x, int y, const char *text, uint8_t scale)
{
    if (!handle || !text || x < 0 || x >= EPD_WIDTH || y < 0 || y >= EPD_HEIGHT || scale < 1 || scale > 4)
        return ESP_ERR_INVALID_ARG;
    const unsigned char *p = (const unsigned char *)text;
    const int origin_x = x;
    while (*p) {
        uint32_t cp = next_codepoint(&p);
        if (cp == '\r') continue;
        if (cp == '\n') { x = origin_x; y += 18 * scale; continue; }
        if (cp == '\t') cp = ' ';
        const int width = (cp >= 0x20 && cp <= 0x7e) ? 8 : 16;
        if (x + width * scale > EPD_WIDTH) { x = origin_x; y += 18 * scale; }
        /* Stop at the lower edge instead of partially drawing a line. */
        if (x + width * scale > EPD_WIDTH || y + 16 * scale > EPD_HEIGHT) return ESP_ERR_INVALID_SIZE;
        size_t offset = glyph_index(cp) * 32;
        if (offset + 32 > (size_t)(font16_end - font16_start)) return ESP_ERR_INVALID_SIZE;
        const uint8_t *glyph = font16_start + offset;
        for (int row = 0; row < 16; row++) {
            for (int col = 0; col < width; col++) {
                if (!(glyph[row * 2 + col / 8] & (0x80 >> (col % 8)))) continue;
                for (int dy = 0; dy < scale; dy++)
                    for (int dx = 0; dx < scale; dx++)
                        epd_set_pixel(handle, x + col * scale + dx, y + row * scale + dy);
            }
        }
        x += width * scale;
    }
    return ESP_OK;
}
