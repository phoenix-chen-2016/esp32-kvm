#pragma once

#include <USBHIDKeyboard.h>

#include "hid_abs_mouse.h"
#include "hid_output.h"

namespace kvm {

// 統一管理 USB OTG 鍵盤與絕對座標滑鼠，實作 IHidOutput 介面。
class HidManager : public IHidOutput {
 public:
  void begin();

  void sendAbsMouse(const AbsMouseState& state) override;
  void sendKeyboard(const KeyboardReport& report) override;
  void releaseAll() override;

 private:
  USBHIDKeyboard keyboard_;
  HidAbsMouse mouse_;
};

}  // namespace kvm
