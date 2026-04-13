/*
 * qr_scanner.h — QR 码扫描模块
 *
 * 使用 OV2640 摄像头 + quirc 库进行 QR 码解码。
 * quirc 是一个轻量级纯 C 的 QR 解码库, 非常适合嵌入式环境。
 *
 * 注意: 需要在 Arduino IDE 中安装 quirc 库,
 *       或从 https://github.com/dlbeer/quirc 手动添加。
 */

#ifndef QR_SCANNER_H
#define QR_SCANNER_H

#include <esp_camera.h>
#include "quirc.h"
#include "config.h"

class QRScanner {
public:

  bool begin() {
    // 配置摄像头
    camera_config_t config;
    config.ledc_channel = LEDC_CHANNEL_0;
    config.ledc_timer   = LEDC_TIMER_0;
    config.pin_d0       = CAM_PIN_D0;
    config.pin_d1       = CAM_PIN_D1;
    config.pin_d2       = CAM_PIN_D2;
    config.pin_d3       = CAM_PIN_D3;
    config.pin_d4       = CAM_PIN_D4;
    config.pin_d5       = CAM_PIN_D5;
    config.pin_d6       = CAM_PIN_D6;
    config.pin_d7       = CAM_PIN_D7;
    config.pin_xclk     = CAM_PIN_XCLK;
    config.pin_pclk     = CAM_PIN_PCLK;
    config.pin_vsync    = CAM_PIN_VSYNC;
    config.pin_href     = CAM_PIN_HREF;
    config.pin_sccb_sda = CAM_PIN_SIOD;
    config.pin_sccb_scl = CAM_PIN_SIOC;
    config.pin_pwdn     = CAM_PIN_PWDN;
    config.pin_reset    = CAM_PIN_RESET;

    config.xclk_freq_hz = XCLK_FREQ;
    config.pixel_format = PIXFORMAT_GRAYSCALE; // QR解码只需灰度
    config.frame_size   = FRAMESIZE_QVGA;      // 320x240
    config.jpeg_quality = 12;
    config.fb_count     = 1;
    config.fb_location  = CAMERA_FB_IN_PSRAM;  // 使用 PSRAM
    config.grab_mode    = CAMERA_GRAB_LATEST;

    // 初始化摄像头
    esp_err_t err = esp_camera_init(&config);
    if (err != ESP_OK) {
      Serial.printf("[Camera] Init failed: 0x%x\n", err);
      return false;
    }

    // 初始化 quirc 解码器
    qr = quirc_new();
    if (!qr) {
      Serial.println("[QR] quirc_new() failed");
      return false;
    }

    if (quirc_resize(qr, 320, 240) < 0) {
      Serial.println("[QR] quirc_resize() failed");
      quirc_destroy(qr);
      qr = nullptr;
      return false;
    }

    initialized = true;
    Serial.println("[Camera] 初始化成功");
    return true;
  }

  /**
   * 尝试扫描一帧图像中的 QR 码。
   * 返回解码后的字符串, 如果没有检测到 QR 码则返回空字符串。
   * 非阻塞调用, 适合在 loop() 中反复调用。
   */
  String scan() {
    if (!initialized) return "";

    // 获取一帧图像
    camera_fb_t *fb = esp_camera_fb_get();
    if (!fb) {
      Serial.println("[Camera] 获取帧失败");
      return "";
    }

    // 将图像数据复制到 quirc 缓冲区
    uint8_t *qrBuf = quirc_begin(qr, NULL, NULL);
    memcpy(qrBuf, fb->buf, fb->width * fb->height);
    quirc_end(qr);

    // 释放摄像头帧缓冲区
    esp_camera_fb_return(fb);

    // 检查检测到的 QR 码数量
    int count = quirc_count(qr);
    for (int i = 0; i < count; i++) {
      struct quirc_code code;
      struct quirc_data data;

      quirc_extract(qr, i, &code);
      quirc_decode_error_t err = quirc_decode(&code, &data);

      if (err == QUIRC_SUCCESS) {
        String result = String((const char*)data.payload, data.payload_len);
        Serial.println("[QR] 解码成功: " + result);
        return result;
      } else {
        Serial.printf("[QR] 解码错误: %s\n", quirc_strerror(err));
      }
    }

    return "";
  }

  void end() {
    if (qr) {
      quirc_destroy(qr);
      qr = nullptr;
    }
    esp_camera_deinit();
    initialized = false;
  }

  ~QRScanner() {
    end();
  }

private:
  struct quirc *qr = nullptr;
  bool initialized = false;
};

#endif // QR_SCANNER_H
