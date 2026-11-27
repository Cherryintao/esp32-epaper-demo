# ESP32-S3 墨水屏示例

这是一个基于 ESP-IDF 的 SSD1619 墨水屏驱动与演示工程，当前适配 4.2 英寸、400×300 的黑白屏（OPM42）。

程序初始化 SPI 和屏幕控制引脚，执行全白清屏，在帧缓冲中绘制居中的方框与交叉线，完成一次全屏刷新后让屏幕进入休眠。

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