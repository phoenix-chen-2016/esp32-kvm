#include "hid_manager.h"

#include <USB.h>
#include <cstring>

namespace kvm {

void HidManager::begin() {
  keyboard_.begin();
  mouse_.begin();
  USB.begin();
}

void HidManager::sendAbsMouse(const AbsMouseState& state) {
  mouse_.send(state.buttons, state.x, state.y, state.wheel);
}

void HidManager::sendKeyboard(const KeyboardReport& report) {
  KeyReport hidReport{};
  hidReport.modifiers = report.modifiers;
  hidReport.reserved = 0;
  std::memcpy(hidReport.keys, report.keys, sizeof(hidReport.keys));
  keyboard_.sendReport(&hidReport);
}

void HidManager::releaseAll() {
  keyboard_.releaseAll();
  mouse_.releaseButtons();
}

}  // namespace kvm
