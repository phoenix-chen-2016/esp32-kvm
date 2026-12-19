#include "hid_abs_mouse.h"

#include <cstring>

namespace kvm {

namespace {

constexpr uint8_t kAbsMouseReportId = HID_REPORT_ID_MOUSE;

// USB HID Report Descriptor: 3 Buttons + Absolute X/Y (0..32767) + Relative Wheel (-127..127)
const uint8_t kAbsMouseReportDescriptor[] = {
    0x05, 0x01,                    // Usage Page (Generic Desktop)
    0x09, 0x02,                    // Usage (Mouse)
    0xA1, 0x01,                    // Collection (Application)
    0x85, kAbsMouseReportId,       //   Report ID (2)
    0x09, 0x01,                    //   Usage (Pointer)
    0xA1, 0x00,                    //   Collection (Physical)
    0x05, 0x09,                    //     Usage Page (Button)
    0x19, 0x01,                    //     Usage Minimum (Button 1)
    0x29, 0x03,                    //     Usage Maximum (Button 3)
    0x15, 0x00,                    //     Logical Minimum (0)
    0x25, 0x01,                    //     Logical Maximum (1)
    0x95, 0x03,                    //     Report Count (3)
    0x75, 0x01,                    //     Report Size (1)
    0x81, 0x02,                    //     Input (Data, Var, Abs)
    0x95, 0x01,                    //     Report Count (1)
    0x75, 0x05,                    //     Report Size (5)
    0x81, 0x03,                    //     Input (Const, Var, Abs) - padding
    0x05, 0x01,                    //     Usage Page (Generic Desktop)
    0x09, 0x30,                    //     Usage (X)
    0x09, 0x31,                    //     Usage (Y)
    0x16, 0x00, 0x00,              //     Logical Minimum (0)
    0x26, 0xFF, 0x7F,              //     Logical Maximum (32767)
    0x75, 0x10,                    //     Report Size (16)
    0x95, 0x02,                    //     Report Count (2)
    0x81, 0x02,                    //     Input (Data, Var, Abs)
    0x09, 0x38,                    //     Usage (Wheel)
    0x15, 0x81,                    //     Logical Minimum (-127)
    0x25, 0x7F,                    //     Logical Maximum (127)
    0x75, 0x08,                    //     Report Size (8)
    0x95, 0x01,                    //     Report Count (1)
    0x81, 0x06,                    //     Input (Data, Var, Rel)
    0xC0,                          //   End Collection (Physical)
    0xC0                           // End Collection (Application)
};

struct __attribute__((packed)) HidAbsMouseReport {
  uint8_t buttons;
  uint16_t x;
  uint16_t y;
  int8_t wheel;
};

}  // namespace

HidAbsMouse::HidAbsMouse() {
  static bool initialized = false;
  if (!initialized) {
    initialized = true;
    hid_.addDevice(this, sizeof(kAbsMouseReportDescriptor));
  }
}

void HidAbsMouse::begin() {
  hid_.begin();
}

uint16_t HidAbsMouse::_onGetDescriptor(uint8_t* buffer) {
  std::memcpy(buffer, kAbsMouseReportDescriptor, sizeof(kAbsMouseReportDescriptor));
  return sizeof(kAbsMouseReportDescriptor);
}

void HidAbsMouse::send(uint8_t buttons, uint16_t x, uint16_t y, int8_t wheel) {
  lastX_ = x;
  lastY_ = y;

  HidAbsMouseReport report{};
  report.buttons = buttons;
  report.x = x;
  report.y = y;
  report.wheel = wheel;

  hid_.SendReport(kAbsMouseReportId, &report, sizeof(report));
}

void HidAbsMouse::releaseButtons() {
  send(0, lastX_, lastY_, 0);
}

}  // namespace kvm
