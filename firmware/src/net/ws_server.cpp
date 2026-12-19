#include "ws_server.h"

#include <Arduino.h>

namespace kvm {

namespace {

class ClientResponder : public IPacketResponder {
 public:
  ClientResponder(WebSocketsServer& server, uint8_t clientNum)
      : server_(server), clientNum_(clientNum) {}

  void sendBinary(const uint8_t* data, size_t len) override {
    server_.sendBIN(clientNum_, data, len);
  }

 private:
  WebSocketsServer& server_;
  uint8_t clientNum_;
};

}  // namespace

WsServer::WsServer(uint16_t port, PacketHandler& handler, IHidOutput& hid)
    : server_(port), handler_(handler), hid_(hid) {}

void WsServer::begin() {
  server_.onEvent([this](uint8_t num, WStype_t type, uint8_t* payload, size_t length) {
    this->onEvent(num, type, payload, length);
  });
  server_.begin();
  Serial.println("[WS] Server started.");
}

void WsServer::loop() {
  server_.loop();
}

void WsServer::onEvent(uint8_t clientNum, WStype_t type, uint8_t* payload, size_t length) {
  switch (type) {
    case WStype_CONNECTED: {
      const IPAddress remoteIp = server_.remoteIP(clientNum);
      Serial.printf("[WS] Client #%u connected from %s\n", clientNum,
                    remoteIp.toString().c_str());
      break;
    }

    case WStype_DISCONNECTED: {
      Serial.printf("[WS] Client #%u disconnected -> releasing all HID inputs\n", clientNum);
      hid_.releaseAll();
      break;
    }

    case WStype_BIN: {
      ClientResponder responder(server_, clientNum);
      handler_.handle(payload, length, &responder);
      break;
    }

    default:
      break;
  }
}

}  // namespace kvm
