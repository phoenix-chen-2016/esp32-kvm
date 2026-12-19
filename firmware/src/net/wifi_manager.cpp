#include "wifi_manager.h"

#include <ESPmDNS.h>
#include <WiFi.h>

#if __has_include("config.h")
#include "config.h"
#else
#include "config.example.h"
#endif

#ifndef HTTP_SERVER_PORT
#define HTTP_SERVER_PORT 80
#endif

#ifndef WIFI_RESET_BTN_PIN
#define WIFI_RESET_BTN_PIN 0
#endif

#ifndef WIFI_RESET_HOLD_MS
#define WIFI_RESET_HOLD_MS 3000
#endif

namespace kvm {

namespace {
constexpr unsigned long kReconnectIntervalMs = 5000;
constexpr unsigned long kResetBtnBootGuardMs = 1000;
}  // namespace

WifiManager::WifiManager(WifiConfigStore& store) : store_(store) {}

void WifiManager::begin() {
  if (WIFI_RESET_BTN_PIN >= 0) {
    pinMode(WIFI_RESET_BTN_PIN, INPUT_PULLUP);
  }

  WiFi.setHostname(MDNS_HOSTNAME);
  loadApConfig();

  const WifiBootMode bootMode = store_.loadMode();
  WifiCredentials staCreds;
  const bool hasSta = store_.loadSta(staCreds);
  if (hasSta) {
    staSsid_ = staCreds.ssid;
  }

  if (bootMode == WifiBootMode::kAp) {
    Serial.println("[WiFi] Boot mode is set to AP; starting AP mode directly.");
    startApFallback();
    apMode_ = true;
  } else if (hasSta) {
    Serial.printf("[WiFi] Loaded STA credentials from NVS (SSID: \"%s\")\n",
                  staCreds.ssid.c_str());
    if (connectSta(staCreds.ssid, staCreds.password)) {
      apMode_ = false;
    } else {
      startApFallback();
      apMode_ = true;
    }
  } else {
    Serial.println("[WiFi] No STA credentials in NVS; starting AP setup mode.");
    startApFallback();
    apMode_ = true;
  }

  startMdns();

  Serial.printf("[WiFi] Ready! WebSocket: ws://%s:%d  (or ws://%s.local:%d)\n",
                ip().toString().c_str(), WS_SERVER_PORT, MDNS_HOSTNAME, WS_SERVER_PORT);
  Serial.printf("[WiFi] Setup page: http://%s/  (or http://%s.local/)\n",
                ip().toString().c_str(), MDNS_HOSTNAME);
}

void WifiManager::loop() {
  pollResetButton();

  if (apMode_ || WiFi.status() == WL_CONNECTED) {
    return;
  }

  const unsigned long now = millis();
  if (now - lastReconnectAttemptMs_ >= kReconnectIntervalMs) {
    lastReconnectAttemptMs_ = now;
    Serial.println("[WiFi] Disconnected, attempting reconnect...");
    WiFi.reconnect();
  }
}

bool WifiManager::isStaConnected() const {
  return !apMode_ && WiFi.status() == WL_CONNECTED;
}

IPAddress WifiManager::ip() const {
  return apMode_ ? WiFi.softAPIP() : WiFi.localIP();
}

int32_t WifiManager::rssi() const {
  return isStaConnected() ? WiFi.RSSI() : 0;
}

void WifiManager::loadApConfig() {
  WifiCredentials apCreds;
  if (store_.loadAp(apCreds) && apCreds.password.length() >= WifiConfigStore::kMinApPassLen) {
    apSsid_ = apCreds.ssid;
    apPass_ = apCreds.password;
    hasCustomAp_ = true;
    Serial.printf("[WiFi] Loaded custom AP config from NVS (SSID: \"%s\")\n", apSsid_.c_str());
  } else {
    apSsid_ = WIFI_AP_SSID;
    apPass_ = WIFI_AP_PASS;
    hasCustomAp_ = false;
  }
}

bool WifiManager::connectSta(const String& ssid, const String& password) {
  Serial.printf("[WiFi] Connecting to STA \"%s\"...\n", ssid.c_str());
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);  // 停用省電以降低 WebSocket 延遲
  WiFi.begin(ssid.c_str(), password.c_str());

  const unsigned long startMs = millis();
  while (WiFi.status() != WL_CONNECTED) {
    if (millis() - startMs >= WIFI_CONNECT_TIMEOUT_MS) {
      Serial.println("\n[WiFi] STA connection timed out.");
      return false;
    }
    delay(250);
    Serial.print('.');
  }

  Serial.printf("\n[WiFi] Connected! IP: %s\n", WiFi.localIP().toString().c_str());
  return true;
}

void WifiManager::startApFallback() {
  Serial.printf("[WiFi] Starting AP \"%s\" (%s)...\n", apSsid_.c_str(),
                hasCustomAp_ ? "custom NVS" : "default");
  // 使用 WIFI_AP_STA 以允許設定頁面在 AP 模式下仍能掃描附近 Wi-Fi 網路。
  WiFi.mode(WIFI_AP_STA);
  WiFi.disconnect(false, false);
  WiFi.softAP(apSsid_.c_str(), apPass_.c_str());
  Serial.printf("[WiFi] AP IP: %s\n", WiFi.softAPIP().toString().c_str());
}

void WifiManager::startMdns() {
  if (MDNS.begin(MDNS_HOSTNAME)) {
    MDNS.addService("ws", "tcp", WS_SERVER_PORT);
    MDNS.addService("http", "tcp", HTTP_SERVER_PORT);
    Serial.printf("[mDNS] Registered %s.local\n", MDNS_HOSTNAME);
  } else {
    Serial.println("[mDNS] Failed to start.");
  }
}

void WifiManager::pollResetButton() {
  if (WIFI_RESET_BTN_PIN < 0 || millis() < kResetBtnBootGuardMs) {
    return;
  }

  const bool pressed = (digitalRead(WIFI_RESET_BTN_PIN) == LOW);
  const unsigned long now = millis();

  if (pressed) {
    if (!resetBtnWasPressed_) {
      resetBtnWasPressed_ = true;
      resetBtnPressedAtMs_ = now;
      Serial.println("[WiFi] BOOT button pressed; hold 3s to factory-reset Wi-Fi & AP...");
    } else if (now - resetBtnPressedAtMs_ >= WIFI_RESET_HOLD_MS) {
      Serial.println("[WiFi] BOOT button held! Clearing all NVS Wi-Fi/AP settings and restarting...");
      store_.clearAll();
      delay(200);
      ESP.restart();
    }
  } else {
    resetBtnWasPressed_ = false;
  }
}

}  // namespace kvm
