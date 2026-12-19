#pragma once

#include <cstddef>
#include <cstdint>

#include "hid_output.h"

namespace kvm {

enum class PacketResult : uint8_t {
  Ok = 0,
  EmptyPacket,
  InvalidLength,
  UnknownType,
};

class PacketHandler {
 public:
  explicit PacketHandler(IHidOutput& hid);

  PacketResult handle(const uint8_t* data, size_t len, IPacketResponder* responder = nullptr);

 private:
  IHidOutput& hid_;
};

}  // namespace kvm
