#include "ws_server.h"

#include <esp_random.h>
#include <lwip/sockets.h>

#include <algorithm>
#include <cstring>

#include "auth_hmac.h"

namespace kvm {

namespace {

constexpr unsigned long kAuthTimeoutMs = 5000;
constexpr unsigned long kTimeoutSweepIntervalMs = 250;
constexpr size_t kMaxWsPayloadSize = 64;

class HttpdWsResponder : public IPacketResponder {
 public:
  explicit HttpdWsResponder(httpd_req_t* req) : req_(req) {}

  void sendBinary(const uint8_t* data, size_t len) override {
    httpd_ws_frame_t frame{};
    frame.final = true;
    frame.type = HTTPD_WS_TYPE_BINARY;
    frame.payload = const_cast<uint8_t*>(data);
    frame.len = len;
    httpd_ws_send_frame(req_, &frame);
  }

 private:
  httpd_req_t* req_;
};

}  // namespace

WsServer::WsServer(PacketHandler& handler, IHidOutput& hid, SecurityConfigStore& securityStore)
    : handler_(handler), hid_(hid), securityStore_(securityStore) {
  mutex_ = xSemaphoreCreateMutex();
}

bool WsServer::attach(httpd_handle_t server, const char* uri) {
  if (server == nullptr || uri == nullptr) {
    return false;
  }
  server_ = server;

  httpd_uri_t wsUri{};
  wsUri.uri = uri;
  wsUri.method = HTTP_GET;
  wsUri.handler = &WsServer::wsUriHandler;
  wsUri.user_ctx = this;
  wsUri.is_websocket = true;
  wsUri.handle_ws_control_frames = true;

  const esp_err_t err = httpd_register_uri_handler(server_, &wsUri);
  if (err != ESP_OK) {
    Serial.printf("[WS] Failed to register %s handler: %d\n", uri, err);
    server_ = nullptr;
    return false;
  }

  Serial.printf("[WS] WebSocket endpoint attached at %s.\n", uri);
  return true;
}

void WsServer::loop() {
  if (server_ == nullptr || mutex_ == nullptr) {
    return;
  }

  const unsigned long now = millis();
  if (now - lastTimeoutSweepMs_ < kTimeoutSweepIntervalMs) {
    return;
  }
  lastTimeoutSweepMs_ = now;

  std::vector<int> timedOutFds;
  if (xSemaphoreTake(mutex_, pdMS_TO_TICKS(10)) == pdTRUE) {
    for (ClientSession* sess : sessions_) {
      if (!sess->authenticated && !sess->timeoutQueued &&
          (now - sess->connectedAtMs >= kAuthTimeoutMs)) {
        sess->timeoutQueued = true;
        timedOutFds.push_back(sess->sockfd);
      }
    }
    xSemaphoreGive(mutex_);
  }

  for (int fd : timedOutFds) {
    Serial.printf("[WS] Client fd=%d auth timeout -> closing\n", fd);
    uint8_t pkt[kAuthResultPacketSize];
    buildAuthResultPacket(AuthStatus::Timeout, pkt);
    queueAsyncBinary(fd, pkt, sizeof(pkt), true);
  }
}

esp_err_t WsServer::wsUriHandler(httpd_req_t* req) {
  auto* self = static_cast<WsServer*>(req->user_ctx);
  return self->handleWsRequest(req);
}

void WsServer::freeSessionCtx(void* ctx) {
  auto* session = static_cast<ClientSession*>(ctx);
  if (session != nullptr && session->owner != nullptr) {
    session->owner->onSessionClosed(session);
  }
  delete session;
}

void WsServer::asyncSendWorkFn(void* arg) {
  auto* work = static_cast<AsyncSendWork*>(arg);
  if (work == nullptr) {
    return;
  }
  if (work->server != nullptr && work->sockfd >= 0) {
    if (httpd_ws_get_fd_info(work->server, work->sockfd) == HTTPD_WS_CLIENT_WEBSOCKET) {
      httpd_ws_frame_t frame{};
      frame.final = true;
      frame.type = HTTPD_WS_TYPE_BINARY;
      frame.payload = work->payload;
      frame.len = work->len;
      httpd_ws_send_frame_async(work->server, work->sockfd, &frame);
    }
    if (work->closeAfter) {
      httpd_sess_trigger_close(work->server, work->sockfd);
    }
  }
  delete work;
}

bool WsServer::queueAsyncBinary(int sockfd, const uint8_t* data, size_t len, bool closeAfter) {
  if (server_ == nullptr || sockfd < 0 || len > kAuthChallengePacketSize) {
    return false;
  }
  auto* work = new AsyncSendWork();
  work->server = server_;
  work->sockfd = sockfd;
  std::memcpy(work->payload, data, len);
  work->len = len;
  work->closeAfter = closeAfter;

  const esp_err_t err = httpd_queue_work(server_, &WsServer::asyncSendWorkFn, work);
  if (err != ESP_OK) {
    Serial.printf("[WS] httpd_queue_work failed: %d\n", err);
    delete work;
    return false;
  }
  return true;
}

esp_err_t WsServer::sendBinarySync(httpd_req_t* req, const uint8_t* data, size_t len) {
  httpd_ws_frame_t frame{};
  frame.final = true;
  frame.type = HTTPD_WS_TYPE_BINARY;
  frame.payload = const_cast<uint8_t*>(data);
  frame.len = len;
  return httpd_ws_send_frame(req, &frame);
}

void WsServer::onSessionClosed(ClientSession* session) {
  bool wasActive = false;
  if (mutex_ != nullptr && xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
    sessions_.erase(std::remove(sessions_.begin(), sessions_.end(), session), sessions_.end());
    if (activeFd_ == session->sockfd) {
      activeFd_ = -1;
      wasActive = true;
    }
    xSemaphoreGive(mutex_);
  }

  if (wasActive) {
    Serial.printf("[WS] Active controller fd=%d disconnected -> releasing all HID inputs\n",
                  session->sockfd);
    hid_.releaseAll();
  } else {
    Serial.printf("[WS] Client fd=%d disconnected\n", session->sockfd);
  }
}

esp_err_t WsServer::handleWsRequest(httpd_req_t* req) {
  const int sockfd = httpd_req_to_sockfd(req);

  // 握手請求（部分 ESP-IDF 版本會回呼 HTTP_GET，直接放行）
  if (req->method == HTTP_GET) {
    return ESP_OK;
  }

  // 2. 讀取 WebSocket Frame 標頭
  httpd_ws_frame_t pkt{};
  esp_err_t ret = httpd_ws_recv_frame(req, &pkt, 0);
  if (ret != ESP_OK) {
    return ret;
  }

  if (pkt.len > kMaxWsPayloadSize) {
    Serial.printf("[WS] Client fd=%d sent oversized frame (%u bytes) -> closing\n", sockfd,
                  static_cast<unsigned>(pkt.len));
    httpd_sess_trigger_close(server_, sockfd);
    return ESP_FAIL;
  }

  uint8_t buf[kMaxWsPayloadSize];
  if (pkt.len > 0) {
    pkt.payload = buf;
    ret = httpd_ws_recv_frame(req, &pkt, pkt.len);
    if (ret != ESP_OK) {
      return ret;
    }
  }

  if (pkt.type == HTTPD_WS_TYPE_CLOSE) {
    httpd_ws_frame_t closeFrame{};
    closeFrame.final = true;
    closeFrame.type = HTTPD_WS_TYPE_CLOSE;
    httpd_ws_send_frame(req, &closeFrame);
    httpd_sess_trigger_close(server_, sockfd);
    return ESP_OK;
  }
  if (pkt.type == HTTPD_WS_TYPE_PING) {
    httpd_ws_frame_t pongFrame{};
    pongFrame.final = true;
    pongFrame.type = HTTPD_WS_TYPE_PONG;
    pongFrame.payload = pkt.payload;
    pongFrame.len = pkt.len;
    return httpd_ws_send_frame(req, &pongFrame);
  }
  if (pkt.type != HTTPD_WS_TYPE_BINARY) {
    return ESP_OK;
  }

  auto* sess = static_cast<ClientSession*>(req->sess_ctx);
  if (sess == nullptr) {
    // 首次互動必須先送出 1-byte AuthChallenge 請求 [0x10]，由伺服器建立 Session 並回覆隨機 Nonce
    if (pkt.len == 1 && buf[0] == static_cast<uint8_t>(PacketType::AuthChallenge)) {
      // 停用 Nagle 演算法，大幅降低鍵鼠小封包與 Ping RTT 延遲
      int nodelay = 1;
      setsockopt(sockfd, IPPROTO_TCP, TCP_NODELAY, &nodelay, sizeof(nodelay));

      sess = new ClientSession();
      sess->owner = this;
      sess->sockfd = sockfd;
      sess->authenticated = false;
      sess->timeoutQueued = false;
      sess->connectedAtMs = millis();
      esp_fill_random(sess->nonce, kAuthNonceSize);

      req->sess_ctx = sess;
      req->free_ctx = &WsServer::freeSessionCtx;

      if (mutex_ != nullptr && xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        sessions_.push_back(sess);
        xSemaphoreGive(mutex_);
      }

      Serial.printf("[WS] Client fd=%d requested challenge -> sending nonce\n", sockfd);
      uint8_t challenge[kAuthChallengePacketSize];
      buildAuthChallengePacket(sess->nonce, challenge);
      return sendBinarySync(req, challenge, sizeof(challenge));
    }

    Serial.printf("[WS] Client fd=%d sent packet before challenge -> closing\n", sockfd);
    uint8_t res[kAuthResultPacketSize];
    buildAuthResultPacket(AuthStatus::Unauthorized, res);
    sendBinarySync(req, res, sizeof(res));
    httpd_sess_trigger_close(server_, sockfd);
    return ESP_OK;
  }

  // 3. 尚未通過驗證：僅接受 AuthResponse 封包
  if (!sess->authenticated) {
    const bool isAuthResp =
        (pkt.len > 0 && buf[0] == static_cast<uint8_t>(PacketType::AuthResponse));
    if (!isAuthResp) {
      Serial.printf("[WS] Client fd=%d sent non-auth packet before login -> closing\n", sockfd);
      uint8_t res[kAuthResultPacketSize];
      buildAuthResultPacket(AuthStatus::Unauthorized, res);
      sendBinarySync(req, res, sizeof(res));
      httpd_sess_trigger_close(server_, sockfd);
      return ESP_OK;
    }

    const String password = securityStore_.loadAuthPassword();
    const bool ok = verifyAuthResponsePacket(
        buf, pkt.len, reinterpret_cast<const uint8_t*>(password.c_str()), password.length(),
        sess->nonce);

    if (!ok) {
      Serial.printf("[WS] Client fd=%d auth failed -> closing\n", sockfd);
      uint8_t res[kAuthResultPacketSize];
      buildAuthResultPacket(AuthStatus::InvalidCredentials, res);
      sendBinarySync(req, res, sizeof(res));
      httpd_sess_trigger_close(server_, sockfd);
      return ESP_OK;
    }

    int previousFd = -1;
    if (mutex_ != nullptr && xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
      if (activeFd_ >= 0 && activeFd_ != sockfd) {
        previousFd = activeFd_;
        for (ClientSession* other : sessions_) {
          if (other->sockfd == previousFd) {
            other->authenticated = false;
            break;
          }
        }
      }
      sess->authenticated = true;
      activeFd_ = sockfd;
      xSemaphoreGive(mutex_);
    }

    if (previousFd >= 0) {
      Serial.printf("[WS] Client fd=%d took over control from fd=%d\n", sockfd, previousFd);
      hid_.releaseAll();
      uint8_t superseded[kAuthResultPacketSize];
      buildAuthResultPacket(AuthStatus::Superseded, superseded);
      queueAsyncBinary(previousFd, superseded, sizeof(superseded), true);
    } else {
      Serial.printf("[WS] Client fd=%d authenticated successfully\n", sockfd);
    }

    uint8_t okPkt[kAuthResultPacketSize];
    buildAuthResultPacket(AuthStatus::Ok, okPkt);
    return sendBinarySync(req, okPkt, sizeof(okPkt));
  }

  // 4. 已驗證且為當前活躍控制端：轉交 PacketHandler 處理 HID 與 Ping
  bool isActive = false;
  if (mutex_ != nullptr && xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
    isActive = (activeFd_ == sockfd);
    xSemaphoreGive(mutex_);
  }
  if (!isActive) {
    return ESP_OK;
  }

  HttpdWsResponder responder(req);
  handler_.handle(buf, pkt.len, &responder);
  return ESP_OK;
}

}  // namespace kvm
