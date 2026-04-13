/*
 * credentials.h — 双层存储: SD卡(身份) + NVS(设备)
 *
 * 存储分层:
 *   MicroSD 卡 (可替换, 跟人走):
 *     - 学号、密码、签到PIN
 *     → 加密后写入 /identity.dat
 *     → 换卡 = 换人
 *
 *   NVS Flash (固定在设备上):
 *     - WiFi SSID / 密码
 *     - 企业WiFi开关
 *     - API URL
 *     - 设备锁屏密码
 *
 * 加密方式: XOR + SHA-256 派生密钥 (生产环境建议升级 AES-256)
 */

#ifndef CREDENTIALS_H
#define CREDENTIALS_H

#include <Preferences.h>
#include <SD.h>
#include <FS.h>
#include <mbedtls/sha256.h>
#include <ArduinoJson.h>
#include "config.h"

class CredentialManager {
public:

  // ============================================================
  //  初始化
  // ============================================================

  void begin(Preferences &p) {
    prefs = &p;
    deriveKey("LittleCard_Default");
  }

  // ============================================================
  //  SD 卡管理
  // ============================================================

  /** 初始化 SD 卡, 返回是否成功 */
  bool initSD() {
    // 配置 SD 卡检测引脚
    pinMode(SD_PIN_DETECT, INPUT_PULLUP);

    if (!isCardInserted()) {
      Serial.println("[SD] 未检测到SD卡");
      sdReady = false;
      return false;
    }

    // 使用自定义 SPI (与TFT共享总线, 独立CS)
    SPIClass *sdSPI = new SPIClass(HSPI);
    sdSPI->begin(SD_PIN_CLK, SD_PIN_MISO, SD_PIN_MOSI, SD_PIN_CS);

    if (!SD.begin(SD_PIN_CS, *sdSPI)) {
      Serial.println("[SD] SD卡挂载失败");
      sdReady = false;
      return false;
    }

    Serial.printf("[SD] 卡类型: %d, 容量: %lluMB\n",
      SD.cardType(), SD.cardSize() / (1024 * 1024));

    sdReady = true;

    // 尝试加载身份数据
    loadIdentity();
    return true;
  }

  /** 卡槽硬件检测: SD卡是否物理插入 */
  bool isCardInserted() {
    return digitalRead(SD_PIN_DETECT) == LOW;
  }

  /** SD卡是否已挂载且可用 */
  bool isSDReady() {
    return sdReady;
  }

  /** SD卡上是否已有身份数据 */
  bool hasIdentity() {
    return identityLoaded;
  }

  // ============================================================
  //  身份数据 — 存在 SD 卡上 (跟人走)
  // ============================================================

  void setStudentId(const String &id) {
    studentId = id;
    saveIdentity();
  }
  String getStudentId() { return studentId; }
  bool hasStudentId() { return studentId.length() > 0; }

  void setPassword(const String &pwd) {
    password = pwd;
    saveIdentity();
  }
  String getPassword() { return password; }

  void setCheckinPIN(const String &pin) {
    checkinPIN = pin;
    saveIdentity();
  }
  String getCheckinPIN() { return checkinPIN; }
  bool hasCheckinPIN() { return checkinPIN.length() == 4; }

  void clearCheckinPIN() {
    checkinPIN = "";
    saveIdentity();
  }

  /** 获取卡主人名称 (可选, 用于显示 "张三的卡") */
  void setOwnerName(const String &name) {
    ownerName = name;
    saveIdentity();
  }
  String getOwnerName() { return ownerName; }

  // ============================================================
  //  初始化一张新的身份SD卡 (写入空白模板)
  // ============================================================

  bool formatNewCard(const String &stuId, const String &pwd,
                     const String &pin, const String &name) {
    if (!sdReady) return false;

    studentId  = stuId;
    password   = pwd;
    checkinPIN = pin;
    ownerName  = name;

    return saveIdentity();
  }

  // ============================================================
  //  设备级配置 — 存在 NVS 里 (跟设备走)
  // ============================================================

  // ---- WiFi ----
  void setWifiSSID(const String &ssid)  { prefs->putString("wifi_ssid", ssid); }
  String getWifiSSID()                  { return prefs->getString("wifi_ssid", ""); }

  void setWifiPassword(const String &p) { putNVSEncrypted("wifi_pass", p); }
  String getWifiPassword()              { return getNVSEncrypted("wifi_pass"); }

  void setEnterpriseWifi(bool v)        { prefs->putBool("wifi_eap", v); }
  bool isEnterpriseWifi()               { return prefs->getBool("wifi_eap", false); }

  // ---- API URL ----
  void setApiUrl(const String &url)     { prefs->putString("api_url", url); }
  String getApiUrl()                    { return prefs->getString("api_url", ""); }

  // ---- 设备锁屏 (可选) ----
  bool hasLockPIN()                     { return prefs->isKey("lock_hash"); }
  void setLockPIN(const String &pin)    { prefs->putString("lock_hash", sha256(pin)); }
  void clearLockPIN()                   { prefs->remove("lock_hash"); }
  bool verifyLockPIN(const String &pin) {
    return prefs->getString("lock_hash", "") == sha256(pin);
  }

private:
  Preferences *prefs;
  bool sdReady = false;
  bool identityLoaded = false;
  uint8_t encryptionKey[32] = {0};

  // 身份数据 (内存缓存, 来源是SD卡)
  String studentId  = "";
  String password   = "";
  String checkinPIN = "";
  String ownerName  = "";

  // ============================================================
  //  SD 卡读写: 加密的 JSON 文件
  // ============================================================

  /**
   * 将身份数据加密后写入 SD 卡:
   * /identity.dat 文件内容 = XOR加密后的十六进制字符串
   * 明文格式: JSON {"sid":"...","pwd":"...","pin":"...","name":"..."}
   */
  bool saveIdentity() {
    if (!sdReady) {
      Serial.println("[SD] 卡未就绪, 无法保存");
      return false;
    }

    // 构造 JSON
    JsonDocument doc;
    doc["sid"]  = studentId;
    doc["pwd"]  = password;
    doc["pin"]  = checkinPIN;
    doc["name"] = ownerName;

    String json;
    serializeJson(doc, json);

    // 加密
    String encrypted = toHex(xorCrypt(json));

    // 写入文件
    File f = SD.open(SD_IDENTITY_FILE, FILE_WRITE);
    if (!f) {
      Serial.println("[SD] 打开文件失败");
      return false;
    }
    f.print(encrypted);
    f.close();

    Serial.println("[SD] 身份数据已保存");
    return true;
  }

  /** 从 SD 卡读取并解密身份数据 */
  bool loadIdentity() {
    if (!sdReady) return false;

    if (!SD.exists(SD_IDENTITY_FILE)) {
      Serial.println("[SD] 未找到身份文件 (新卡)");
      identityLoaded = false;
      return false;
    }

    File f = SD.open(SD_IDENTITY_FILE, FILE_READ);
    if (!f) {
      Serial.println("[SD] 读取文件失败");
      return false;
    }

    String encrypted = f.readString();
    f.close();

    // 解密
    String json = xorCrypt(fromHex(encrypted));

    // 解析 JSON
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, json);
    if (err) {
      Serial.println("[SD] JSON解析失败: " + String(err.c_str()));
      identityLoaded = false;
      return false;
    }

    studentId  = doc["sid"].as<String>();
    password   = doc["pwd"].as<String>();
    checkinPIN = doc["pin"].as<String>();
    ownerName  = doc["name"].as<String>();

    identityLoaded = true;
    Serial.println("[SD] 身份已加载: " + ownerName +
                   " (" + studentId + ")");
    return true;
  }

  // ============================================================
  //  NVS 加密读写 (设备级数据)
  // ============================================================

  void putNVSEncrypted(const char* key, const String &value) {
    prefs->putString(key, toHex(xorCrypt(value)));
  }

  String getNVSEncrypted(const char* key) {
    String hex = prefs->getString(key, "");
    if (hex.length() == 0) return "";
    return xorCrypt(fromHex(hex));
  }

  // ============================================================
  //  加密工具
  // ============================================================

  String sha256(const String &input) {
    uint8_t hash[32];
    mbedtls_sha256_context ctx;
    mbedtls_sha256_init(&ctx);
    mbedtls_sha256_starts(&ctx, 0);
    mbedtls_sha256_update(&ctx,
      (const uint8_t*)input.c_str(), input.length());
    mbedtls_sha256_finish(&ctx, hash);
    mbedtls_sha256_free(&ctx);

    String result = "";
    for (int i = 0; i < 32; i++) {
      char hex[3];
      sprintf(hex, "%02x", hash[i]);
      result += hex;
    }
    return result;
  }

  void deriveKey(const String &seed) {
    String salted = "LittleCard_Salt_" + seed + "_2024";
    mbedtls_sha256_context ctx;
    mbedtls_sha256_init(&ctx);
    mbedtls_sha256_starts(&ctx, 0);
    mbedtls_sha256_update(&ctx,
      (const uint8_t*)salted.c_str(), salted.length());
    mbedtls_sha256_finish(&ctx, encryptionKey);
    mbedtls_sha256_free(&ctx);
  }

  String xorCrypt(const String &data) {
    String result = "";
    for (size_t i = 0; i < data.length(); i++) {
      result += (char)(data[i] ^ encryptionKey[i % 32]);
    }
    return result;
  }

  String toHex(const String &data) {
    String hex = "";
    for (size_t i = 0; i < data.length(); i++) {
      char buf[3];
      sprintf(buf, "%02x", (uint8_t)data[i]);
      hex += buf;
    }
    return hex;
  }

  String fromHex(const String &hex) {
    String result = "";
    for (size_t i = 0; i < hex.length(); i += 2) {
      char byte = (char)strtol(hex.substring(i, i+2).c_str(), NULL, 16);
      result += byte;
    }
    return result;
  }
};

#endif // CREDENTIALS_H
