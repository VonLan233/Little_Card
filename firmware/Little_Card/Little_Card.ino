/*
 * Little Card — 校园自动签到卡
 * 主控: ESP32-S3 + OV2640 + ST7789 TFT + 4x3 矩阵键盘 + MicroSD
 *
 * 功能:
 *   1. 连接学生 WiFi 网络 (支持 WPA2-PSK / WPA2-Enterprise)
 *   2. 摄像头扫描签到二维码
 *   3. 键盘输入签到 PIN (学校系统要求的4位密码)
 *   4. MicroSD 卡作为可替换身份模块 (换卡=换人)
 *   5. 可选的设备锁屏保护
 *
 * 存储分层:
 *   SD 卡 (跟人走): 学号、密码、签到PIN、姓名
 *   NVS  (跟设备走): WiFi配置、API地址、锁屏密码
 *
 * 签到流程:
 *   插入SD卡 → 连接WiFi → 扫描QR码 → 输入签到PIN → 提交签到
 *
 * 依赖库:
 *   - ESP32 Board Package (v2.0.0+)
 *   - TFT_eSPI (by Bodmer)
 *   - Keypad (by Mark Stanley & Alexander Brevig)
 *   - quirc (QR解码)
 *   - ArduinoJson (by Benoit Blanchon)
 *   - SD (ESP32 内置)
 */

#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_wpa2.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <esp_camera.h>
#include <TFT_eSPI.h>
#include <Keypad.h>
#include <ArduinoJson.h>
#include <SD.h>
#include "quirc.h"
#include "config.h"
#include "credentials.h"
#include "qr_scanner.h"
#include "display_ui.h"

// ============================================================
//  全局对象
// ============================================================
TFT_eSPI tft = TFT_eSPI();
Preferences prefs;
CredentialManager credMgr;
QRScanner qrScanner;
DisplayUI ui(tft);

// 矩阵键盘
const byte ROWS = 4;
const byte COLS = 3;
char keys[ROWS][COLS] = {
  {'1','2','3'},
  {'4','5','6'},
  {'7','8','9'},
  {'*','0','#'}
};
byte rowPins[ROWS] = {PIN_KBD_ROW1, PIN_KBD_ROW2, PIN_KBD_ROW3, PIN_KBD_ROW4};
byte colPins[COLS] = {PIN_KBD_COL1, PIN_KBD_COL2, PIN_KBD_COL3};
Keypad keypad = Keypad(makeKeymap(keys), rowPins, colPins, ROWS, COLS);

// 状态机
enum AppState {
  STATE_NO_CARD,       // 未插入SD卡, 等待插卡
  STATE_LOCK_SCREEN,   // 设备锁屏 (可选)
  STATE_MAIN_MENU,     // 主菜单
  STATE_CHECKIN_SCAN,  // 签到: 扫码
  STATE_CHECKIN_PIN,   // 签到: 输入签到PIN
  STATE_WIFI_SETUP,    // WiFi 设置
  STATE_CRED_SETUP,    // 学号密码设置 (写入SD卡)
  STATE_PIN_SETUP,     // 签到PIN设置 (写入SD卡)
  STATE_LOCK_SETUP,    // 设备锁屏设置
  STATE_NEW_CARD,      // 初始化新SD卡
};
AppState currentState = STATE_NO_CARD;

// 全局缓冲区
String inputBuffer = "";
String scannedQRData = "";
int menuSelection = 0;
bool lastCardState = false;  // 上一次检测的SD卡插入状态

// ============================================================
//  setup()
// ============================================================
void setup() {
  Serial.begin(115200);
  Serial.println("\n[Little Card] 启动中...");

  // 初始化 TFT 屏幕
  tft.init();
  tft.setRotation(0);
  tft.fillScreen(TFT_BLACK);
  ui.showSplash();
  delay(1500);

  // 初始化 NVS (设备级配置)
  prefs.begin("littlecard", false);
  credMgr.begin(prefs);

  // 初始化摄像头
  if (!qrScanner.begin()) {
    ui.showError("摄像头初始化失败!");
    Serial.println("[ERROR] Camera init failed");
    while (1) delay(1000);
  }

  // 尝试初始化 SD 卡
  if (credMgr.initSD()) {
    Serial.println("[Boot] SD卡已加载");
    lastCardState = true;
    enterMainFlow();
  } else {
    Serial.println("[Boot] 未检测到SD卡");
    lastCardState = false;
    currentState = STATE_NO_CARD;
    ui.showNoCard();
  }
}

// ============================================================
//  loop() — 主循环
// ============================================================
void loop() {
  // === SD 卡热插拔检测 ===
  checkCardChange();

  // === 状态机 ===
  char key = keypad.getKey();

  switch (currentState) {
    case STATE_NO_CARD:
      // 等待插卡, 什么都不做 (靠 checkCardChange 触发)
      break;
    case STATE_LOCK_SCREEN:
      handleLockScreen(key);
      break;
    case STATE_MAIN_MENU:
      handleMainMenu(key);
      break;
    case STATE_CHECKIN_SCAN:
      handleCheckinScan(key);
      break;
    case STATE_CHECKIN_PIN:
      handleCheckinPIN(key);
      break;
    case STATE_WIFI_SETUP:
      handleWifiSetup(key);
      break;
    case STATE_CRED_SETUP:
      handleCredSetup(key);
      break;
    case STATE_PIN_SETUP:
      handlePINSetup(key);
      break;
    case STATE_LOCK_SETUP:
      handleLockSetup(key);
      break;
    case STATE_NEW_CARD:
      handleNewCard(key);
      break;
  }

  delay(10);
}

// ============================================================
//  SD 卡热插拔检测
// ============================================================
void checkCardChange() {
  bool cardNow = credMgr.isCardInserted();

  if (cardNow && !lastCardState) {
    // === 卡刚插入 ===
    Serial.println("[SD] 检测到卡插入");
    delay(300); // 等待接触稳定

    if (credMgr.initSD()) {
      if (credMgr.hasIdentity()) {
        // 已有身份数据
        String name = credMgr.getOwnerName();
        String sid  = credMgr.getStudentId();
        ui.showCardLoaded(name, sid);
        delay(1500);
        enterMainFlow();
      } else {
        // 空白卡, 进入初始化流程
        currentState = STATE_NEW_CARD;
        ui.showMessage("新卡", "检测到空白SD卡\n1.串口写入身份\n2.键盘输入学号");
      }
    } else {
      ui.showError("SD卡读取失败!");
      delay(2000);
      ui.showNoCard();
      currentState = STATE_NO_CARD;
    }
  } else if (!cardNow && lastCardState) {
    // === 卡被拔出 ===
    Serial.println("[SD] 卡已拔出");
    WiFi.disconnect();
    currentState = STATE_NO_CARD;
    ui.showNoCard();
  }

  lastCardState = cardNow;
}

/** 进入主流程 (锁屏或直接进菜单) */
void enterMainFlow() {
  if (credMgr.hasLockPIN()) {
    currentState = STATE_LOCK_SCREEN;
    inputBuffer = "";
    ui.showPINScreen("设备解锁", inputBuffer);
  } else {
    currentState = STATE_MAIN_MENU;
    menuSelection = 0;
    ui.showMainMenu(menuSelection, credMgr.getOwnerName());
  }
}

// ============================================================
//  设备锁屏 (可选)
// ============================================================
void handleLockScreen(char key) {
  if (!key) return;

  if (key == '*') {
    inputBuffer = "";
    ui.showPINScreen("设备解锁", inputBuffer);
  } else if (key == '#') {
    if (credMgr.verifyLockPIN(inputBuffer)) {
      ui.showSuccess("解锁成功!");
      delay(600);
      inputBuffer = "";
      currentState = STATE_MAIN_MENU;
      ui.showMainMenu(menuSelection, credMgr.getOwnerName());
    } else {
      ui.showError("密码错误!");
      delay(1000);
      inputBuffer = "";
      ui.showPINScreen("设备解锁", inputBuffer);
    }
  } else if (key >= '0' && key <= '9' && inputBuffer.length() < 6) {
    inputBuffer += key;
    ui.showPINScreen("设备解锁", inputBuffer);
  }
}

// ============================================================
//  主菜单
// ============================================================
void handleMainMenu(char key) {
  if (!key) return;

  if (key == '1') {
    currentState = STATE_CHECKIN_SCAN;
    startCheckin();
  } else if (key == '2') {
    currentState = STATE_WIFI_SETUP;
    ui.showWifiSetupMenu();
  } else if (key == '3') {
    currentState = STATE_CRED_SETUP;
    inputBuffer = "";
    ui.showCredSetupMenu();
  } else if (key == '4') {
    currentState = STATE_PIN_SETUP;
    inputBuffer = "";
    String savedPin = credMgr.getCheckinPIN();
    if (savedPin.length() > 0) {
      ui.showMessage("签到PIN", "当前: " + savedPin +
        "\n输入新PIN按#保存\n*清除已保存PIN");
    } else {
      ui.showMessage("签到PIN", "输入4位签到PIN\n按#确认保存");
    }
  } else if (key == '*') {
    currentState = STATE_LOCK_SETUP;
    ui.showMessage("设备锁屏", "1.设置锁屏密码\n2.关闭锁屏\n*返回");
  }
}

// ============================================================
//  签到流程 第1步: 连WiFi + 扫码
// ============================================================
void startCheckin() {
  // 检查SD卡身份
  if (!credMgr.hasStudentId()) {
    ui.showError("SD卡无身份数据!\n请先设置学号");
    delay(2000);
    currentState = STATE_MAIN_MENU;
    ui.showMainMenu(menuSelection, credMgr.getOwnerName());
    return;
  }

  ui.showMessage("签到", "正在连接WiFi...");

  if (!connectWiFi()) {
    ui.showError("WiFi连接失败!");
    delay(2000);
    currentState = STATE_MAIN_MENU;
    ui.showMainMenu(menuSelection, credMgr.getOwnerName());
    return;
  }

  ui.showSuccess("WiFi已连接!");
  delay(500);
  ui.showMessage("扫码签到", "对准二维码...\n*取消");
}

void handleCheckinScan(char key) {
  if (key == '*') {
    WiFi.disconnect();
    currentState = STATE_MAIN_MENU;
    ui.showMainMenu(menuSelection, credMgr.getOwnerName());
    return;
  }

  String qrData = qrScanner.scan();

  if (qrData.length() > 0) {
    Serial.println("[QR] 扫描到: " + qrData);
    scannedQRData = qrData;

    ui.showSuccess("扫码成功!");
    delay(800);

    // 检查是否有保存的签到PIN
    if (credMgr.hasCheckinPIN()) {
      ui.showMessage("签到PIN", "使用已保存PIN?\n# 确认使用\n* 手动输入");
      currentState = STATE_CHECKIN_PIN;
      inputBuffer = "__SAVED__";
    } else {
      inputBuffer = "";
      currentState = STATE_CHECKIN_PIN;
      ui.showPINScreen("输入签到PIN", inputBuffer);
    }
  }
}

// ============================================================
//  签到流程 第2步: 输入签到PIN → 提交
// ============================================================
void handleCheckinPIN(char key) {
  if (!key) return;

  if (inputBuffer == "__SAVED__") {
    if (key == '#') {
      submitCheckin(scannedQRData, credMgr.getCheckinPIN());
      return;
    } else if (key == '*') {
      inputBuffer = "";
      ui.showPINScreen("输入签到PIN", inputBuffer);
      return;
    }
    return;
  }

  if (key == '*') {
    if (inputBuffer.length() > 0) {
      inputBuffer = "";
      ui.showPINScreen("输入签到PIN", inputBuffer);
    } else {
      WiFi.disconnect();
      scannedQRData = "";
      currentState = STATE_MAIN_MENU;
      ui.showMainMenu(menuSelection, credMgr.getOwnerName());
    }
  } else if (key == '#' && inputBuffer.length() == 4) {
    submitCheckin(scannedQRData, inputBuffer);
  } else if (key >= '0' && key <= '9' && inputBuffer.length() < 4) {
    inputBuffer += key;
    ui.showPINScreen("输入签到PIN", inputBuffer);
    if (inputBuffer.length() == 4) {
      ui.showPINReady("输入签到PIN", inputBuffer);
    }
  }
}

void submitCheckin(const String &qrData, const String &pin) {
  ui.showMessage("签到中", "正在提交...");
  bool success = performCheckin(qrData, pin);

  if (success) {
    ui.showSuccess("签到成功!");
  } else {
    ui.showError("签到失败!");
  }

  delay(3000);
  WiFi.disconnect();
  scannedQRData = "";
  inputBuffer = "";
  currentState = STATE_MAIN_MENU;
  ui.showMainMenu(menuSelection, credMgr.getOwnerName());
}

bool performCheckin(const String &qrData, const String &pin) {
  /*
   * TODO: 根据学校签到系统实际 API 修改此处!
   * 用浏览器 F12 → Network 抓包分析你学校的签到请求。
   */

  HTTPClient http;
  String studentId = credMgr.getStudentId();
  String password  = credMgr.getPassword();

  if (qrData.startsWith("http://") || qrData.startsWith("https://")) {
    http.begin(qrData);
    http.addHeader("Content-Type", "application/json");

    JsonDocument doc;
    doc["studentId"] = studentId;
    doc["password"]  = password;
    doc["pin"]       = pin;
    doc["timestamp"] = millis();

    String payload;
    serializeJson(doc, payload);
    Serial.println("[HTTP] POST: " + payload);

    int httpCode = http.POST(payload);
    Serial.printf("[HTTP] Response: %d\n", httpCode);
    http.end();
    return (httpCode >= 200 && httpCode < 300);
  }

  // QR 不是URL, 发送到默认 API
  String apiUrl = credMgr.getApiUrl();
  if (apiUrl.length() == 0) apiUrl = DEFAULT_API_URL;

  http.begin(apiUrl);
  http.addHeader("Content-Type", "application/json");

  JsonDocument doc;
  doc["studentId"]   = studentId;
  doc["password"]    = password;
  doc["pin"]         = pin;
  doc["checkinCode"] = qrData;

  String payload;
  serializeJson(doc, payload);

  int httpCode = http.POST(payload);
  http.end();
  return (httpCode >= 200 && httpCode < 300);
}

// ============================================================
//  WiFi 连接
// ============================================================
bool connectWiFi() {
  String ssid = credMgr.getWifiSSID();
  String wifiPass = credMgr.getWifiPassword();
  bool useEnterprise = credMgr.isEnterpriseWifi();

  if (ssid.length() == 0) {
    Serial.println("[WiFi] SSID 未配置");
    return false;
  }

  Serial.println("[WiFi] 连接到: " + ssid);

  if (useEnterprise) {
    String eapId  = credMgr.getStudentId();
    String eapPwd = credMgr.getPassword();
    WiFi.disconnect(true);
    WiFi.mode(WIFI_STA);
    esp_wifi_sta_wpa2_ent_set_identity(
      (uint8_t*)eapId.c_str(), eapId.length());
    esp_wifi_sta_wpa2_ent_set_username(
      (uint8_t*)eapId.c_str(), eapId.length());
    esp_wifi_sta_wpa2_ent_set_password(
      (uint8_t*)eapPwd.c_str(), eapPwd.length());
    esp_wifi_sta_wpa2_ent_enable();
    WiFi.begin(ssid.c_str());
  } else {
    WiFi.begin(ssid.c_str(), wifiPass.c_str());
  }

  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 30) {
    delay(500);
    attempts++;
    ui.showProgress("连接WiFi", attempts * 100 / 30);
  }

  return (WiFi.status() == WL_CONNECTED);
}

// ============================================================
//  WiFi 设置
// ============================================================
void handleWifiSetup(char key) {
  if (!key) return;

  if (key == '*') {
    currentState = STATE_MAIN_MENU;
    ui.showMainMenu(menuSelection, credMgr.getOwnerName());
    return;
  }

  if (key == '1') {
    ui.showMessage("WiFi设置", "请通过串口发送:\nSSID,密码\n波特率:115200");
    unsigned long start = millis();
    while (millis() - start < 30000) {
      char k = keypad.getKey();
      if (k == '*') break;
      if (Serial.available()) {
        String input = Serial.readStringUntil('\n');
        input.trim();
        int comma = input.indexOf(',');
        if (comma > 0) {
          credMgr.setWifiSSID(input.substring(0, comma));
          credMgr.setWifiPassword(input.substring(comma + 1));
          ui.showSuccess("WiFi已保存!");
          delay(1500);
          break;
        }
      }
      delay(50);
    }
    currentState = STATE_MAIN_MENU;
    ui.showMainMenu(menuSelection, credMgr.getOwnerName());
  } else if (key == '2') {
    bool cur = credMgr.isEnterpriseWifi();
    credMgr.setEnterpriseWifi(!cur);
    ui.showSuccess(!cur ? "已切换: 企业WiFi" : "已切换: 个人WiFi");
    delay(2000);
    currentState = STATE_MAIN_MENU;
    ui.showMainMenu(menuSelection, credMgr.getOwnerName());
  }
}

// ============================================================
//  学号密码设置 (写入SD卡)
// ============================================================
void handleCredSetup(char key) {
  if (!key) return;

  if (key == '*') {
    currentState = STATE_MAIN_MENU;
    ui.showMainMenu(menuSelection, credMgr.getOwnerName());
    return;
  }

  if (key == '1') {
    // 串口输入
    ui.showMessage("写入SD卡", "串口发送:\n学号,密码,姓名\n波特率:115200");
    unsigned long start = millis();
    while (millis() - start < 30000) {
      char k = keypad.getKey();
      if (k == '*') break;
      if (Serial.available()) {
        String input = Serial.readStringUntil('\n');
        input.trim();
        int c1 = input.indexOf(',');
        int c2 = input.indexOf(',', c1 + 1);
        if (c1 > 0) {
          String sid  = input.substring(0, c1);
          String pwd  = (c2 > 0) ? input.substring(c1+1, c2) : input.substring(c1+1);
          String name = (c2 > 0) ? input.substring(c2+1) : "";
          credMgr.setStudentId(sid);
          credMgr.setPassword(pwd);
          if (name.length() > 0) credMgr.setOwnerName(name);
          ui.showSuccess("已写入SD卡!\n" + name + " " + sid);
          delay(2000);
          break;
        }
      }
      delay(50);
    }
    currentState = STATE_MAIN_MENU;
    ui.showMainMenu(menuSelection, credMgr.getOwnerName());

  } else if (key == '2') {
    // 数字键盘输入学号
    inputBuffer = "";
    ui.showInput("输入学号", inputBuffer);
    while (true) {
      char k = keypad.getKey();
      if (!k) { delay(10); continue; }
      if (k == '#') {
        credMgr.setStudentId(inputBuffer);
        ui.showSuccess("学号已写入SD卡:\n" + inputBuffer);
        delay(1500);
        break;
      } else if (k == '*') {
        inputBuffer = "";
        ui.showInput("输入学号", inputBuffer);
      } else if (k >= '0' && k <= '9') {
        inputBuffer += k;
        ui.showInput("学号", inputBuffer);
      }
    }
    currentState = STATE_MAIN_MENU;
    ui.showMainMenu(menuSelection, credMgr.getOwnerName());
  }
}

// ============================================================
//  签到PIN设置 (写入SD卡)
// ============================================================
void handlePINSetup(char key) {
  if (!key) return;

  if (key == '*') {
    if (inputBuffer.length() == 0 && credMgr.hasCheckinPIN()) {
      credMgr.clearCheckinPIN();
      ui.showSuccess("已清除签到PIN\n签到时需手动输入");
      delay(1500);
    }
    inputBuffer = "";
    currentState = STATE_MAIN_MENU;
    ui.showMainMenu(menuSelection, credMgr.getOwnerName());
    return;
  }

  if (key >= '0' && key <= '9' && inputBuffer.length() < 4) {
    inputBuffer += key;
    ui.showPINScreen("设置签到PIN", inputBuffer);
  }

  if (key == '#' && inputBuffer.length() == 4) {
    credMgr.setCheckinPIN(inputBuffer);
    ui.showSuccess("签到PIN已写入SD卡!");
    delay(2000);
    inputBuffer = "";
    currentState = STATE_MAIN_MENU;
    ui.showMainMenu(menuSelection, credMgr.getOwnerName());
  }
}

// ============================================================
//  设备锁屏设置 (存NVS, 跟设备走)
// ============================================================
void handleLockSetup(char key) {
  if (!key) return;

  if (key == '*') {
    currentState = STATE_MAIN_MENU;
    ui.showMainMenu(menuSelection, credMgr.getOwnerName());
    return;
  }

  if (key == '1') {
    String pin1 = "", pin2 = "";
    ui.showPINScreen("设置锁屏密码", pin1);
    while (pin1.length() < 4) {
      char k = keypad.getKey();
      if (k == '*') { pin1 = ""; ui.showPINScreen("设置锁屏密码", pin1); }
      else if (k >= '0' && k <= '9') { pin1 += k; ui.showPINScreen("设置锁屏密码", pin1); }
      delay(10);
    }
    delay(300);
    ui.showPINScreen("再次确认", pin2);
    while (pin2.length() < 4) {
      char k = keypad.getKey();
      if (k == '*') { pin2 = ""; ui.showPINScreen("再次确认", pin2); }
      else if (k >= '0' && k <= '9') { pin2 += k; ui.showPINScreen("再次确认", pin2); }
      delay(10);
    }
    if (pin1 == pin2) {
      credMgr.setLockPIN(pin1);
      ui.showSuccess("锁屏密码已设置!");
    } else {
      ui.showError("两次不一致!");
    }
    delay(1500);
    currentState = STATE_MAIN_MENU;
    ui.showMainMenu(menuSelection, credMgr.getOwnerName());
  } else if (key == '2') {
    credMgr.clearLockPIN();
    ui.showSuccess("锁屏已关闭!");
    delay(1500);
    currentState = STATE_MAIN_MENU;
    ui.showMainMenu(menuSelection, credMgr.getOwnerName());
  }
}

// ============================================================
//  初始化空白SD卡
// ============================================================
void handleNewCard(char key) {
  if (!key) return;

  if (key == '*') {
    currentState = STATE_MAIN_MENU;
    ui.showMainMenu(menuSelection, credMgr.getOwnerName());
    return;
  }

  if (key == '1') {
    // 串口写入完整身份
    ui.showMessage("写入新卡", "串口发送:\n学号,密码,PIN,姓名\n波特率:115200");
    unsigned long start = millis();
    while (millis() - start < 60000) {
      char k = keypad.getKey();
      if (k == '*') break;
      if (Serial.available()) {
        String input = Serial.readStringUntil('\n');
        input.trim();
        // 格式: 学号,密码,PIN,姓名
        int c1 = input.indexOf(',');
        int c2 = input.indexOf(',', c1+1);
        int c3 = input.indexOf(',', c2+1);
        if (c1 > 0 && c2 > 0) {
          String sid  = input.substring(0, c1);
          String pwd  = input.substring(c1+1, c2);
          String pin  = (c3 > 0) ? input.substring(c2+1, c3) : input.substring(c2+1);
          String name = (c3 > 0) ? input.substring(c3+1) : "";

          if (credMgr.formatNewCard(sid, pwd, pin, name)) {
            ui.showSuccess("新卡写入成功!\n" + name + " " + sid);
          } else {
            ui.showError("写入失败!");
          }
          delay(2000);
          break;
        }
      }
      delay(50);
    }
    currentState = STATE_MAIN_MENU;
    ui.showMainMenu(menuSelection, credMgr.getOwnerName());

  } else if (key == '2') {
    // 键盘输入学号 (基础模式)
    inputBuffer = "";
    ui.showInput("输入学号", inputBuffer);
    while (true) {
      char k = keypad.getKey();
      if (!k) { delay(10); continue; }
      if (k == '#') {
        credMgr.setStudentId(inputBuffer);
        ui.showSuccess("学号已写入:\n" + inputBuffer);
        delay(1500);
        break;
      } else if (k == '*') {
        inputBuffer = "";
        ui.showInput("输入学号", inputBuffer);
      } else if (k >= '0' && k <= '9') {
        inputBuffer += k;
        ui.showInput("学号", inputBuffer);
      }
    }
    // 继续输入密码 (也是纯数字的话)
    ui.showMessage("提示", "密码请通过串口发送\n或按#跳过");
    unsigned long start = millis();
    while (millis() - start < 15000) {
      char k = keypad.getKey();
      if (k == '#') break;
      if (Serial.available()) {
        String pwd = Serial.readStringUntil('\n');
        pwd.trim();
        credMgr.setPassword(pwd);
        ui.showSuccess("密码已写入!");
        delay(1000);
        break;
      }
      delay(50);
    }
    currentState = STATE_MAIN_MENU;
    ui.showMainMenu(menuSelection, credMgr.getOwnerName());
  }
}
