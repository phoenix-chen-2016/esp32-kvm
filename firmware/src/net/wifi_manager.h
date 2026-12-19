#pragma once

#include <Arduino.h>

#include "wifi_config_store.h"

namespace kvm {

// 管理 Wi-Fi STA 連線（由 NVS 讀取）、AP 熱點 Fallback（支援 NVS 自訂）、mDNS 與 BOOT 鍵重置。
class WifiManager {
 public:
  explicit WifiManager(WifiConfigStore& store);

  void begin();
  void loop();

  bool isApMode() const { return apMode_; }
  bool isStaConnected() const;
  IPAddress ip() const;
  const String& staSsid() const { return staSsid_; }
  const String& apSsid() const { return apSsid_; }
  bool hasCustomAp() const { return hasCustomAp_; }
  int32_t rssi() const;

 private:
  void loadApConfig();
  bool connectSta(const String& ssid, const String& password);
  void startApFallback();
  void startMdns();
  void pollResetButton();

  WifiConfigStore& store_;
  bool apMode_ = false;
  String staSsid_;
  String apSsid_;
  String apPass_;
  bool hasCustomAp_ = false;
  unsigned long lastReconnectAttemptMs_ = 0;

  bool resetBtnWasPressed_ = false;
  unsigned long resetBtnPressedAtMs_ = 0;
};

}  // namespace kvm
