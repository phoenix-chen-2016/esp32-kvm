#pragma once

#include <Arduino.h>
#include <esp_http_server.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include <cstdint>
#include <vector>

#include "hid_output.h"
#include "packet_handler.h"
#include "protocol.h"
#include "security_config_store.h"

namespace kvm {

// 掛載於共用 esp_https_server (/ws) 的 WebSocket 控制端點：
// - 與設定頁面共用 Port 80 (ws://.../ws) 或 Port 443 (wss://.../ws)
// - 連線後執行 HMAC-SHA256 Challenge-Response 驗證（逾時未驗證自動斷線）
// - 單一控制端限制（新連線驗證通過時中斷舊連線並釋放鍵鼠按鍵）
// - 僅在活躍控制端斷線時釋放全部鍵鼠按鍵，避免未驗證連線干擾操作
class WsServer {
 public:
  WsServer(PacketHandler& handler, IHidOutput& hid, SecurityConfigStore& securityStore);

  bool attach(httpd_handle_t server, const char* uri = "/ws");
  void loop();

 private:
  struct ClientSession {
    WsServer* owner;
    int sockfd;
    bool authenticated;
    bool timeoutQueued;
    uint8_t nonce[kAuthNonceSize];
    unsigned long connectedAtMs;
  };

  struct AsyncSendWork {
    httpd_handle_t server;
    int sockfd;
    uint8_t payload[kAuthChallengePacketSize];
    size_t len;
    bool closeAfter;
  };

  esp_err_t handleWsRequest(httpd_req_t* req);
  void onSessionClosed(ClientSession* session);

  static esp_err_t wsUriHandler(httpd_req_t* req);
  static void freeSessionCtx(void* ctx);
  static void asyncSendWorkFn(void* arg);

  bool queueAsyncBinary(int sockfd, const uint8_t* data, size_t len, bool closeAfter);
  esp_err_t sendBinarySync(httpd_req_t* req, const uint8_t* data, size_t len);

  PacketHandler& handler_;
  IHidOutput& hid_;
  SecurityConfigStore& securityStore_;

  httpd_handle_t server_ = nullptr;

  SemaphoreHandle_t mutex_ = nullptr;
  std::vector<ClientSession*> sessions_;
  int activeFd_ = -1;
  unsigned long lastTimeoutSweepMs_ = 0;
};

}  // namespace kvm
