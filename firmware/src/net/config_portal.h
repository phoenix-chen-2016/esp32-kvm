#pragma once

#include <Arduino.h>
#include <DNSServer.h>
#include <esp_https_server.h>

#include <atomic>
#include <memory>

#include "protocol.h"
#include "security_config_store.h"
#include "wifi_config_store.h"
#include "wifi_manager.h"

class WebServer;

namespace kvm {

// 提供 Wi-Fi、AP 與安全／TLS 設定頁面：
// - 有上傳 TLS 憑證時於 Port 443 啟用 HTTPS，並在 Port 80 自動導向 HTTPS
// - 未上傳憑證（或 TLS 啟動失敗）時於 Port 80 提供 HTTP
// - 免帳號、僅密碼 HMAC-SHA256 Challenge-Response 登入 + HttpOnly Session Cookie
class ConfigPortal {
 public:
  ConfigPortal(uint16_t httpPort, WifiManager& wifiManager, WifiConfigStore& store,
               SecurityConfigStore& securityStore);
  ~ConfigPortal();

  void begin();
  void loop();
  bool isHttpsActive() const { return httpsActive_; }
  httpd_handle_t serverHandle() const { return portalServer_; }

 private:
  bool startPortalServer(bool useTls);
  void startHttpRedirectServer();
  bool requireAuth(httpd_req_t* req);
  bool readPostBody(httpd_req_t* req, String& out, size_t maxLen);
  void scheduleRestart();

  esp_err_t handleRoot(httpd_req_t* req);
  esp_err_t handleAuthChallenge(httpd_req_t* req);
  esp_err_t handleAuthLogin(httpd_req_t* req);
  esp_err_t handleAuthLogout(httpd_req_t* req);
  esp_err_t handleStatus(httpd_req_t* req);
  esp_err_t handleScan(httpd_req_t* req);
  esp_err_t handleSaveWifi(httpd_req_t* req);
  esp_err_t handleSaveAp(httpd_req_t* req);
  esp_err_t handleSaveMode(httpd_req_t* req);
  esp_err_t handleSaveAuth(httpd_req_t* req);
  esp_err_t handleSaveTls(httpd_req_t* req);
  esp_err_t handleClearTls(httpd_req_t* req);
  esp_err_t handleClearWifi(httpd_req_t* req);
  esp_err_t handleFactoryReset(httpd_req_t* req);
  esp_err_t handleReboot(httpd_req_t* req);
  esp_err_t handleNotFound(httpd_req_t* req);

  static esp_err_t routeRoot(httpd_req_t* req);
  static esp_err_t routeAuthChallenge(httpd_req_t* req);
  static esp_err_t routeAuthLogin(httpd_req_t* req);
  static esp_err_t routeAuthLogout(httpd_req_t* req);
  static esp_err_t routeStatus(httpd_req_t* req);
  static esp_err_t routeScan(httpd_req_t* req);
  static esp_err_t routeSaveWifi(httpd_req_t* req);
  static esp_err_t routeSaveAp(httpd_req_t* req);
  static esp_err_t routeSaveMode(httpd_req_t* req);
  static esp_err_t routeSaveAuth(httpd_req_t* req);
  static esp_err_t routeSaveTls(httpd_req_t* req);
  static esp_err_t routeClearTls(httpd_req_t* req);
  static esp_err_t routeClearWifi(httpd_req_t* req);
  static esp_err_t routeFactoryReset(httpd_req_t* req);
  static esp_err_t routeReboot(httpd_req_t* req);
  static esp_err_t routeNotFound(httpd_req_t* req, httpd_err_code_t err);

  static esp_err_t sendJson(httpd_req_t* req, const char* status, const String& json);
  static String escapeJson(const String& input);
  static String toHex(const uint8_t* data, size_t len);
  static bool fromHex(const String& hex, uint8_t* out, size_t outLen);
  static String extractCookieValue(const String& cookieHeader, const char* name);
  static String urlDecode(const String& input);
  static String getFormParam(const String& body, const char* key);

  uint16_t httpPort_;
  WifiManager& wifiManager_;
  WifiConfigStore& store_;
  SecurityConfigStore& securityStore_;

  httpd_handle_t portalServer_ = nullptr;
  std::unique_ptr<WebServer> redirectServer_;
  DNSServer dnsServer_;
  bool dnsStarted_ = false;
  bool httpsActive_ = false;
  String tlsCert_;
  String tlsKey_;

  std::atomic<bool> restartPending_{false};
  std::atomic<unsigned long> restartAtMs_{0};

  // 登入 Challenge Nonce（單次有效、60 秒逾時）
  uint8_t loginNonce_[kAuthNonceSize]{};
  bool loginNonceValid_ = false;
  unsigned long loginNonceAtMs_ = 0;

  // 已登入 Session Token（HttpOnly Cookie，30 分鐘閒置逾時）
  String sessionToken_;
  unsigned long sessionLastUsedMs_ = 0;
};

}  // namespace kvm
