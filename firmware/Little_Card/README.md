# Little Card 固件

## 快速开始

### 1. 安装 Arduino IDE 和 ESP32 支持

1. 下载 [Arduino IDE 2.x](https://www.arduino.cc/en/software)
2. 打开 **文件 → 首选项 → 附加开发板管理器网址**，添加：
   ```
   https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json
   ```
3. 打开 **工具 → 开发板 → 开发板管理器**，搜索 `esp32` 并安装

### 2. 安装依赖库

在 **工具 → 管理库** 中搜索并安装：

| 库名 | 作者 | 用途 |
|------|------|------|
| TFT_eSPI | Bodmer | TFT 屏幕驱动 |
| Keypad | Mark Stanley | 矩阵键盘 |
| ArduinoJson | Benoit Blanchon | JSON 解析 |
| quirc | dlbeer | QR 码解码 |

### 3. 配置 TFT_eSPI

TFT_eSPI 需要手动配置引脚。找到库的安装目录，编辑 `User_Setup.h`：

```cpp
// 注释掉默认驱动, 启用 ST7789
#define ST7789_DRIVER

#define TFT_WIDTH  240
#define TFT_HEIGHT 240

// 引脚配置 (与 config.h 一致)
#define TFT_MOSI 35
#define TFT_SCLK 36
#define TFT_CS   33
#define TFT_DC   34
#define TFT_RST  37
#define TFT_BL   45

#define SPI_FREQUENCY  40000000
```

### 4. 开发板设置

在 Arduino IDE 中选择：
- **开发板**: ESP32S3 Dev Module
- **PSRAM**: OPI PSRAM
- **Flash Size**: 16MB
- **Partition Scheme**: Huge APP (3MB No OTA)
- **Upload Speed**: 921600

### 5. 编译上传

1. 用 USB 线连接 ESP32-S3 开发板
2. 选择正确的串口
3. 点击 **上传**

## 首次使用

1. **配置WiFi**（一次性，存在设备上）：开机后进主菜单 → 2.WiFi设置 → 通过串口发送 `SSID,密码`
2. **写入身份SD卡**（每人一张）：插入空白MicroSD卡 → 通过串口发送 `学号,密码,签到PIN,姓名`
3. **日常签到**：插入你的SD卡 → 按1签到 → 扫码 → 输入/自动填入签到PIN → 完成
4. **借卡给朋友**：拔出你的SD卡，插入朋友的卡即可

## 适配你的学校

**最重要的一步**：修改 `Little_Card.ino` 中的 `performCheckin()` 函数，使其匹配你学校签到系统的 API。你需要了解：

1. 签到二维码里包含什么数据（URL？签到码？）
2. 学校签到 API 的地址和请求格式
3. 是否需要先登录获取 token

可以在电脑上先用浏览器抓包分析学校签到系统的网络请求。

## 文件结构

```
Little_Card/
├── Little_Card.ino    # 主程序 (状态机 + 业务逻辑)
├── config.h           # 引脚定义和全局配置
├── credentials.h      # 凭证加密存储管理
├── qr_scanner.h       # QR 码扫描模块
├── display_ui.h       # TFT 屏幕 UI 界面
└── README.md          # 本文件
```
