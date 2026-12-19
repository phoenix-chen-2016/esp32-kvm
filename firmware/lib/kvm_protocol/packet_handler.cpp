#include "packet_handler.h"

#include <cstring>

namespace kvm {

namespace {

uint16_t readUint16LE(const uint8_t* ptr) {
  return static_cast<uint16_t>(ptr[0]) | (static_cast<uint16_t>(ptr[1]) << 8);
}

uint16_t clampCoord(uint16_t value) {
  return value > kAbsMouseMaxCoord ? kAbsMouseMaxCoord : value;
}

}  // namespace

PacketHandler::PacketHandler(IHidOutput& hid) : hid_(hid) {}

PacketResult PacketHandler::handle(const uint8_t* data, size_t len, IPacketResponder* responder) {
  if (data == nullptr || len == 0) {
    return PacketResult::EmptyPacket;
  }

  const auto type = static_cast<PacketType>(data[0]);
  switch (type) {
    case PacketType::AbsMouse: {
      if (len != kAbsMousePacketSize) {
        return PacketResult::InvalidLength;
      }
      AbsMouseState state{};
      state.buttons = data[1] & kMouseButtonMask;
      state.x = clampCoord(readUint16LE(&data[2]));
      state.y = clampCoord(readUint16LE(&data[4]));
      state.wheel = static_cast<int8_t>(data[6]);
      hid_.sendAbsMouse(state);
      return PacketResult::Ok;
    }

    case PacketType::Keyboard: {
      if (len != kKeyboardPacketSize) {
        return PacketResult::InvalidLength;
      }
      KeyboardReport report{};
      report.modifiers = data[1];
      report.reserved = 0;
      std::memcpy(report.keys, &data[3], kKeyboardKeyCount);
      hid_.sendKeyboard(report);
      return PacketResult::Ok;
    }

    case PacketType::ReleaseAll: {
      if (len != kReleaseAllPacketSize) {
        return PacketResult::InvalidLength;
      }
      hid_.releaseAll();
      return PacketResult::Ok;
    }

    case PacketType::Ping: {
      if (len != kPingPacketSize) {
        return PacketResult::InvalidLength;
      }
      if (responder != nullptr) {
        responder->sendBinary(data, len);
      }
      return PacketResult::Ok;
    }

    default:
      return PacketResult::UnknownType;
  }
}

}  // namespace kvm
