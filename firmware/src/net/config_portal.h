#pragma once

#include <Arduino.h>
#include <DNSServer.h>
#include <WebServer.h>

#include "wifi_config_store.h"
#include "wifi_manager.h"

namespace kvm {

// 提供 Port 80 Wi-Fi 與 AP 設定頁面（AP 與 STA 模式皆可用），並於 AP 模式啟用 Captive Portal。
class ConfigPortal {
 public:
  ConfigPortal(uint16_t port, WifiManager& wifiManager, WifiConfigStore& store);

  void begin();
  void loop();

 private:
  void handleRoot();
  void handleStatus();
  void handleScan();
  void handleSaveWifi();
  void handleSaveAp();
  void handleSaveMode();
  void handleClearWifi();
  void handleFactoryReset();
  void handleReboot();
  void handleNotFound();
  void scheduleRestart();

  static String escapeJson(const String& input);

  WifiManager& wifiManager_;
  WifiConfigStore& store_;
  WebServer server_;
  DNSServer dnsServer_;
  bool dnsStarted_ = false;
  bool restartPending_ = false;
  unsigned long restartAtMs_ = 0;
};

}  // namespace kvm
