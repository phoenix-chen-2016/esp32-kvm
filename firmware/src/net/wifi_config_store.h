#pragma once

#include <Arduino.h>

namespace kvm {

struct WifiCredentials {
  String ssid;
  String password;
};

enum class WifiBootMode : uint8_t {
  kSta = 0,
  kAp = 1,
};

// 使用 ESP32 內建 NVS (Preferences) 持久化儲存 STA、自訂 AP 與啟動模式設定。
class WifiConfigStore {
 public:
  static constexpr size_t kMaxSsidLen = 32;
  static constexpr size_t kMinApPassLen = 8;
  static constexpr size_t kMaxPassLen = 63;

  // 啟動模式（STA 或固定 AP）
  WifiBootMode loadMode() const;
  bool saveMode(WifiBootMode mode) const;

  // STA（連上的 Wi-Fi）設定
  bool loadSta(WifiCredentials& out) const;
  bool saveSta(const String& ssid, const String& password) const;
  bool clearSta() const;

  // 自訂 AP（ESP32 自己的熱點）設定
  bool loadAp(WifiCredentials& out) const;
  bool saveAp(const String& ssid, const String& password) const;
  bool clearAp() const;

  // 恢復出廠預設（清除 STA 與自訂 AP）
  bool clearAll() const;
};

}  // namespace kvm
