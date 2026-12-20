#include <Arduino.h>

#if __has_include("config.h")
#include "config.h"
#else
#include "config.example.h"
#endif

#ifndef HTTP_SERVER_PORT
#define HTTP_SERVER_PORT 80
#endif

#include "hid/hid_manager.h"
#include "net/config_portal.h"
#include "net/security_config_store.h"
#include "net/wifi_config_store.h"
#include "net/wifi_manager.h"
#include "net/ws_server.h"
#include "packet_handler.h"

namespace {

kvm::HidManager hidManager;
kvm::PacketHandler packetHandler(hidManager);
kvm::WifiConfigStore wifiConfigStore;
kvm::SecurityConfigStore securityConfigStore;
kvm::WifiManager wifiManager(wifiConfigStore);
kvm::ConfigPortal configPortal(HTTP_SERVER_PORT, wifiManager, wifiConfigStore, securityConfigStore);
kvm::WsServer wsServer(packetHandler, hidManager, securityConfigStore);

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("\n=== ESP32-S3 Web KVM ===");

  hidManager.begin();
  wifiManager.begin();
  configPortal.begin();
  wsServer.attach(configPortal.serverHandle(), "/ws");
}

void loop() {
  wifiManager.loop();
  configPortal.loop();
  wsServer.loop();
}
