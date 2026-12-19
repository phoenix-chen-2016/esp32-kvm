#pragma once

#include <WebSocketsServer.h>
#include <cstdint>

#include "hid_output.h"
#include "packet_handler.h"

namespace kvm {

// 管理 WebSocket Server，將收到的 Binary 封包交給 PacketHandler，
// 並在連線中斷時自動釋放全部鍵鼠按鍵以防卡鍵。
class WsServer {
 public:
  WsServer(uint16_t port, PacketHandler& handler, IHidOutput& hid);

  void begin();
  void loop();

 private:
  void onEvent(uint8_t clientNum, WStype_t type, uint8_t* payload, size_t length);

  WebSocketsServer server_;
  PacketHandler& handler_;
  IHidOutput& hid_;
};

}  // namespace kvm
