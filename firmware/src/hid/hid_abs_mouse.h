#pragma once

#include <USBHID.h>
#include <cstdint>

namespace kvm {

// 自訂 USB HID 絕對座標滑鼠（座標範圍 0..32767，含左/右/中鍵與滾輪）。
class HidAbsMouse : public USBHIDDevice {
 public:
  HidAbsMouse();

  void begin();
  void send(uint8_t buttons, uint16_t x, uint16_t y, int8_t wheel);
  void releaseButtons();

  uint16_t _onGetDescriptor(uint8_t* buffer) override;

 private:
  USBHID hid_;
  uint16_t lastX_ = 0;
  uint16_t lastY_ = 0;
};

}  // namespace kvm
