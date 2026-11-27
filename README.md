# ESP32-S3 墨水屏示例

这是一个基于 ESP-IDF 的 SSD1619 墨水屏驱动与演示工程，当前适配 4.2 英寸、400×300 的黑白屏（OPM42）。

程序初始化 SPI 和屏幕控制引脚，执行全白清屏，在帧缓冲中绘制中文、英文、数字和换行示例，完成一次全屏刷新后让屏幕进入休眠。

## 当前接线

| 信号 | ESP32-S3 GPIO |
| --- | ---: |
| CS | 15 |
| DC | 7 |
| RST | 6 |
| BUSY | 16 |
| MOSI | 5 |
| SCLK | 4 |

引脚、SPI 主机与频率可在 `main/epaper_main.c` 的 `epd_config_t` 中修改。

## 工程结构

```text
main/                         应用入口和显示演示
components/epaper_driver/     SSD1619 驱动、帧缓冲与刷新波形
sdkconfig                     当前 ESP32-S3 构建配置
```

本地的 `EPaperDrive/` 是移植时使用的上游 Arduino 参考库，不纳入本仓库；其原始项目见 [HalfSweetStudio/EPaperDrive](https://github.com/HalfSweetStudio/EPaperDrive)。

## 构建与烧录

在已加载 ESP-IDF 环境的终端中执行：

```powershell
idf.py set-target esp32s3
idf.py build
idf.py -p COMx flash monitor
```

将 `COMx` 替换为开发板实际串口。退出串口监视器可按 `Ctrl-]`。


1 = 使用帧缓冲
2 = 全黑
3 = 全白
## 文字显示

源码保存为 UTF-8，文字绘制只修改缓存，最后调用全刷显示：

```c
epd_clear_buffer(epd);
ESP_ERROR_CHECK(epd_draw_text(epd, 16, 16, "你好，墨水屏！", 2));
ESP_ERROR_CHECK(epd_draw_text(epd, 16, 64, "ESP32-S3 0123456789", 1));
ESP_ERROR_CHECK(epd_display_full(epd, 1));
```

`x, y` 是文字左上角；英文和数字基础字宽 8、汉字字宽 16，基础高度 16。
`scale` 支持 1～4 倍整数缩放。支持 `\n` 换行、右边界自动折行，换行回到起始 X。
黑字透明背景，重写内容前需要清理缓存。文字超出底边返回 `ESP_ERR_INVALID_SIZE`，已绘制部分保留。

字库覆盖 ASCII、基本汉字区 U+4E00～U+9FFF、中文标点区 U+3000～U+303F、
全角字符区 U+FF00～U+FFEF；其他字符（例如 emoji、扩展汉字）和错误 UTF-8 显示 `?`。
不支持完整 Unicode 排版或组合字符。字库随固件烧录，无需上传文件系统。

字库文件及生成说明见 `components/epaper_driver/fonts/README.md`。
如需替换字体，在 Windows 项目根目录执行 `powershell -ExecutionPolicy Bypass -File tools/Generate-Font.ps1`。

## 显示方向

像素接口统一将画面旋转 180°，再应用屏幕 RAM 方向映射。
文字坐标以旋转后的观察方向为准；画点、擦点、读点使用相同映射。
`epd_get_buffer()` 返回底层 RAM 布局，直接写缓存不会自动转换坐标。

字库生成在 16×16 画布的 `(0, 0)` 绘制，避免负 Y 偏移裁掉中文顶部。
