#pragma once

#include <cstddef>
#include <cstdint>

namespace kvm {

enum class PacketType : uint8_t {
  AbsMouse = 0x01,
  Keyboard = 0x02,
  ReleaseAll = 0x03,
  Ping = 0x04,
};

constexpr size_t kAbsMousePacketSize = 7;
constexpr size_t kKeyboardPacketSize = 9;
constexpr size_t kReleaseAllPacketSize = 1;
constexpr size_t kPingPacketSize = 5;

constexpr uint16_t kAbsMouseMaxCoord = 32767;
constexpr uint8_t kMouseButtonMask = 0x07;  // bit0=left, bit1=right, bit2=middle
constexpr size_t kKeyboardKeyCount = 6;

struct AbsMouseState {
  uint8_t buttons;
  uint16_t x;
  uint16_t y;
  int8_t wheel;
};

struct KeyboardReport {
  uint8_t modifiers;
  uint8_t reserved;
  uint8_t keys[kKeyboardKeyCount];
};

}  // namespace kvm
