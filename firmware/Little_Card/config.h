/*
 * config.h — 硬件引脚定义与全局配置
 */

#ifndef CONFIG_H
#define CONFIG_H

// ============================================================
//  摄像头引脚定义 (OV2640 DVP → ESP32-S3)
// ============================================================
#define CAM_PIN_PWDN    38
#define CAM_PIN_RESET   39
#define CAM_PIN_XCLK    15
#define CAM_PIN_SIOD     4  // I2C SDA
#define CAM_PIN_SIOC     5  // I2C SCL

#define CAM_PIN_D7      16
#define CAM_PIN_D6      17
#define CAM_PIN_D5      18
#define CAM_PIN_D4      12
#define CAM_PIN_D3      10
#define CAM_PIN_D2       8
#define CAM_PIN_D1       9
#define CAM_PIN_D0      11

#define CAM_PIN_VSYNC    6
#define CAM_PIN_HREF     7
#define CAM_PIN_PCLK    13

#define XCLK_FREQ    20000000  // 20MHz

// ============================================================
//  TFT 显示屏引脚 (ST7789 SPI)
//  注意: TFT_eSPI 需要在 User_Setup.h 中配置这些引脚
//  或在 platformio.ini 中通过 build_flags 定义
// ============================================================
#define TFT_PIN_SCL     36
#define TFT_PIN_SDA     35
#define TFT_PIN_DC      34
#define TFT_PIN_CS      33
#define TFT_PIN_RST     37
#define TFT_PIN_BL      45

// ============================================================
//  4x3 矩阵键盘引脚
// ============================================================
#define PIN_KBD_ROW1     1
#define PIN_KBD_ROW2     2
#define PIN_KBD_ROW3     3
#define PIN_KBD_ROW4    14
#define PIN_KBD_COL1    21
#define PIN_KBD_COL2    47
#define PIN_KBD_COL3    48

// ============================================================
//  MicroSD 卡引脚 (SPI — 与 TFT 共享 SPI 总线, 独立 CS)
//  SD 卡作为可替换身份模块, 存储学号/密码/签到PIN
// ============================================================
#define SD_PIN_CS       40
#define SD_PIN_MOSI     35  // 与 TFT 共享
#define SD_PIN_MISO     41  // SD 卡独有 (TFT 不需要 MISO)
#define SD_PIN_CLK      36  // 与 TFT 共享
#define SD_PIN_DETECT   42  // 卡槽插入检测引脚 (低电平=已插入)

// SD 卡上的身份文件路径
#define SD_IDENTITY_FILE "/identity.dat"  // 加密的身份数据文件

// ============================================================
//  其他配置
// ============================================================
#define PIN_LENGTH       4     // PIN 码长度
#define MAX_PIN_ATTEMPTS 5     // 最大 PIN 错误尝试次数
#define QR_SCAN_TIMEOUT  30000 // QR 扫描超时 (ms)
#define WIFI_TIMEOUT     15000 // WiFi 连接超时 (ms)

// 默认签到 API (需要根据学校实际情况修改)
#define DEFAULT_API_URL  "https://checkin.example.edu.cn/api/checkin"

// NVS 命名空间 (仅存WiFi等设备级配置)
#define NVS_NAMESPACE    "littlecard"

#endif // CONFIG_H
