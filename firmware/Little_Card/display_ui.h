/*
 * display_ui.h — TFT 屏幕 UI 界面
 *
 * 使用 TFT_eSPI 库驱动 1.3" ST7789 240x240 TFT 屏幕。
 * 提供各种 UI 界面: 启动画面、PIN输入、主菜单、消息提示等。
 *
 * 注意: TFT_eSPI 需要配置 User_Setup.h, 见 README。
 */

#ifndef DISPLAY_UI_H
#define DISPLAY_UI_H

#include <TFT_eSPI.h>

// 颜色定义
#define COLOR_BG        TFT_BLACK
#define COLOR_PRIMARY   0x1E9F   // 蓝色
#define COLOR_SUCCESS   0x07E0   // 绿色
#define COLOR_ERROR     0xF800   // 红色
#define COLOR_WARNING   0xFBE0   // 橙色
#define COLOR_TEXT       TFT_WHITE
#define COLOR_DIM        0x7BEF  // 灰色
#define COLOR_ACCENT     0x07FF  // 青色

class DisplayUI {
public:
  DisplayUI(TFT_eSPI &display) : tft(display) {}

  // ---- 启动画面 ----
  void showSplash() {
    tft.fillScreen(COLOR_BG);

    // 绘制卡片图标
    tft.fillRoundRect(70, 50, 100, 60, 8, COLOR_PRIMARY);
    tft.drawRoundRect(70, 50, 100, 60, 8, COLOR_ACCENT);
    tft.setTextColor(COLOR_TEXT);
    tft.setTextSize(1);
    tft.setTextDatum(MC_DATUM);
    tft.drawString("LC", 120, 80, 4);

    tft.setTextColor(COLOR_TEXT);
    tft.drawString("Little Card", 120, 140, 4);

    tft.setTextColor(COLOR_DIM);
    tft.drawString("Campus Check-in", 120, 170, 2);
    tft.drawString("v1.0.0", 120, 220, 1);
  }

  // ---- PIN 输入界面 (通用: 签到PIN / 锁屏密码) ----
  void showPINScreen(const String &title, const String &pin) {
    tft.fillScreen(COLOR_BG);

    tft.setTextColor(COLOR_PRIMARY);
    tft.setTextDatum(MC_DATUM);
    tft.drawString(title, 120, 40, 2);

    // 绘制 PIN 圆点
    int dotY = 100;
    int dotSpacing = 40;
    int startX = 120 - (PIN_DOT_COUNT - 1) * dotSpacing / 2;

    for (int i = 0; i < PIN_DOT_COUNT; i++) {
      int x = startX + i * dotSpacing;
      if (i < (int)pin.length()) {
        tft.fillCircle(x, dotY, 10, COLOR_ACCENT);
      } else {
        tft.drawCircle(x, dotY, 10, COLOR_DIM);
      }
    }

    tft.setTextColor(COLOR_DIM);
    tft.drawString("# 确认  * 清除", 120, 180, 2);
  }

  // ---- PIN 输入完成, 显示确认提示 ----
  void showPINReady(const String &title, const String &pin) {
    tft.fillScreen(COLOR_BG);

    tft.setTextColor(COLOR_PRIMARY);
    tft.setTextDatum(MC_DATUM);
    tft.drawString(title, 120, 30, 2);

    // 4个实心圆
    int dotY = 85;
    int dotSpacing = 40;
    int startX = 120 - (PIN_DOT_COUNT - 1) * dotSpacing / 2;
    for (int i = 0; i < PIN_DOT_COUNT; i++) {
      tft.fillCircle(startX + i * dotSpacing, dotY, 10, COLOR_ACCENT);
    }

    // 强调确认按钮
    tft.fillRoundRect(60, 130, 120, 40, 8, COLOR_SUCCESS);
    tft.setTextColor(COLOR_TEXT);
    tft.drawString("按 # 提交", 120, 150, 2);

    tft.setTextColor(COLOR_DIM);
    tft.drawString("* 重新输入", 120, 200, 2);
  }

  // ---- 无 SD 卡界面 ----
  void showNoCard() {
    tft.fillScreen(COLOR_BG);

    // SD 卡图标 (简单矩形 + 缺角)
    tft.drawRect(85, 40, 70, 80, COLOR_DIM);
    tft.fillTriangle(85, 40, 85, 60, 105, 40, COLOR_BG); // 缺角
    tft.drawLine(85, 60, 105, 40, COLOR_DIM);
    tft.setTextColor(COLOR_DIM);
    tft.setTextDatum(MC_DATUM);
    tft.drawString("SD", 120, 85, 4);

    tft.setTextColor(COLOR_WARNING);
    tft.drawString("请插入SD卡", 120, 150, 4);

    tft.setTextColor(COLOR_DIM);
    tft.drawString("每人一张卡, 存储你的身份", 120, 190, 2);
    tft.drawString("换卡 = 换人", 120, 215, 2);
  }

  // ---- SD 卡加载成功 ----
  void showCardLoaded(const String &name, const String &studentId) {
    tft.fillScreen(COLOR_BG);

    tft.fillCircle(120, 70, 30, COLOR_SUCCESS);
    // SD 卡 + 对勾
    tft.setTextColor(COLOR_TEXT);
    tft.setTextDatum(MC_DATUM);
    tft.drawString("SD", 120, 65, 2);
    tft.drawLine(110, 75, 117, 83, COLOR_TEXT);
    tft.drawLine(117, 83, 132, 63, COLOR_TEXT);

    tft.setTextColor(COLOR_TEXT);
    if (name.length() > 0) {
      tft.drawString(name + " 的卡", 120, 125, 4);
    }
    tft.setTextColor(COLOR_DIM);
    tft.drawString(studentId, 120, 160, 2);
  }

  // ---- 主菜单 (显示当前卡主人) ----
  void showMainMenu(int selected, const String &ownerName = "") {
    tft.fillScreen(COLOR_BG);

    // 标题栏 (带卡主人名字)
    tft.fillRect(0, 0, 240, 35, COLOR_PRIMARY);
    tft.setTextColor(COLOR_TEXT);
    tft.setTextDatum(MC_DATUM);
    if (ownerName.length() > 0) {
      tft.drawString("LC - " + ownerName, 120, 18, 2);
    } else {
      tft.drawString("Little Card", 120, 18, 2);
    }

    // 菜单项
    const char* items[] = {
      "1. 签到 (扫码)",
      "2. WiFi 设置",
      "3. 学号密码 [SD]",
      "4. 签到PIN  [SD]"
    };

    int startY = 50;
    int itemHeight = 38;

    for (int i = 0; i < 4; i++) {
      int y = startY + i * itemHeight;

      if (i == selected) {
        tft.fillRoundRect(10, y, 220, 30, 5, COLOR_PRIMARY);
        tft.setTextColor(COLOR_TEXT);
      } else {
        tft.drawRoundRect(10, y, 220, 30, 5, COLOR_DIM);
        tft.setTextColor(COLOR_DIM);
      }

      tft.setTextDatum(ML_DATUM);
      tft.drawString(items[i], 25, y + 15, 2);
    }

    // 底部提示
    tft.setTextColor(COLOR_DIM);
    tft.setTextDatum(MC_DATUM);
    tft.drawString("* 设备锁屏设置", 120, 225, 1);
  }

  // ---- WiFi 设置菜单 ----
  void showWifiSetupMenu() {
    tft.fillScreen(COLOR_BG);

    tft.setTextColor(COLOR_PRIMARY);
    tft.setTextDatum(MC_DATUM);
    tft.drawString("WiFi 设置", 120, 30, 4);

    tft.setTextColor(COLOR_TEXT);
    tft.drawString("1. 串口配置WiFi", 120, 90, 2);
    tft.drawString("2. 切换企业/个人", 120, 125, 2);

    tft.setTextColor(COLOR_DIM);
    tft.drawString("* 返回", 120, 200, 2);
  }

  // ---- 凭证设置菜单 ----
  void showCredSetupMenu() {
    tft.fillScreen(COLOR_BG);

    tft.setTextColor(COLOR_PRIMARY);
    tft.setTextDatum(MC_DATUM);
    tft.drawString("学号密码", 120, 30, 4);

    tft.setTextColor(COLOR_TEXT);
    tft.drawString("1. 串口输入(推荐)", 120, 90, 2);
    tft.drawString("2. 键盘输入学号", 120, 125, 2);

    tft.setTextColor(COLOR_DIM);
    tft.drawString("* 返回", 120, 200, 2);
  }

  // ---- 通用消息 ----
  void showMessage(const String &title, const String &message) {
    tft.fillScreen(COLOR_BG);

    tft.setTextColor(COLOR_PRIMARY);
    tft.setTextDatum(MC_DATUM);
    tft.drawString(title, 120, 40, 4);

    tft.setTextColor(COLOR_TEXT);
    int y = 100;
    int start = 0;
    for (int i = 0; i <= (int)message.length(); i++) {
      if (i == (int)message.length() || message[i] == '\n') {
        String line = message.substring(start, i);
        tft.drawString(line, 120, y, 2);
        y += 25;
        start = i + 1;
      }
    }
  }

  // ---- 成功提示 ----
  void showSuccess(const String &message) {
    tft.fillScreen(COLOR_BG);

    tft.fillCircle(120, 80, 30, COLOR_SUCCESS);
    tft.drawLine(105, 80, 115, 92, COLOR_TEXT);
    tft.drawLine(115, 92, 138, 68, COLOR_TEXT);
    tft.drawLine(106, 80, 116, 92, COLOR_TEXT);
    tft.drawLine(116, 92, 139, 68, COLOR_TEXT);

    tft.setTextColor(COLOR_SUCCESS);
    tft.setTextDatum(MC_DATUM);

    // 支持多行
    int y = 135;
    int start = 0;
    for (int i = 0; i <= (int)message.length(); i++) {
      if (i == (int)message.length() || message[i] == '\n') {
        tft.drawString(message.substring(start, i), 120, y, 2);
        y += 22;
        start = i + 1;
      }
    }
  }

  // ---- 错误提示 ----
  void showError(const String &message) {
    tft.fillScreen(COLOR_BG);

    tft.fillCircle(120, 80, 30, COLOR_ERROR);
    tft.drawLine(105, 65, 135, 95, COLOR_TEXT);
    tft.drawLine(135, 65, 105, 95, COLOR_TEXT);
    tft.drawLine(106, 65, 136, 95, COLOR_TEXT);
    tft.drawLine(136, 65, 106, 95, COLOR_TEXT);

    tft.setTextColor(COLOR_ERROR);
    tft.setTextDatum(MC_DATUM);
    tft.drawString(message, 120, 140, 2);
  }

  // ---- 进度条 ----
  void showProgress(const String &title, int percent) {
    tft.fillRect(20, 110, 200, 30, COLOR_BG);

    static String lastTitle = "";
    if (lastTitle != title) {
      tft.fillScreen(COLOR_BG);
      tft.setTextColor(COLOR_PRIMARY);
      tft.setTextDatum(MC_DATUM);
      tft.drawString(title, 120, 60, 4);
      lastTitle = title;
    }

    tft.drawRoundRect(20, 110, 200, 25, 5, COLOR_DIM);

    int fillWidth = (int)(196.0 * percent / 100.0);
    if (fillWidth > 0) {
      tft.fillRoundRect(22, 112, fillWidth, 21, 4, COLOR_PRIMARY);
    }

    tft.setTextColor(COLOR_TEXT);
    tft.setTextDatum(MC_DATUM);
    tft.drawString(String(percent) + "%", 120, 160, 2);
  }

  // ---- 文本输入显示 ----
  void showInput(const String &label, const String &value) {
    tft.fillScreen(COLOR_BG);

    tft.setTextColor(COLOR_PRIMARY);
    tft.setTextDatum(MC_DATUM);
    tft.drawString(label, 120, 40, 2);

    tft.setTextColor(COLOR_TEXT);
    tft.drawString(value, 120, 100, 4);

    tft.setTextColor(COLOR_DIM);
    tft.drawString("# 确认  * 清除", 120, 170, 2);
  }

private:
  TFT_eSPI &tft;
  static const int PIN_DOT_COUNT = 4;
};

#endif // DISPLAY_UI_H
