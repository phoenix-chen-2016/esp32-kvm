#include <unity.h>

#include <cstring>
#include <vector>

#include "packet_handler.h"

namespace {

class MockHidOutput : public kvm::IHidOutput {
 public:
  int mouseCalls = 0;
  int keyboardCalls = 0;
  int releaseAllCalls = 0;
  kvm::AbsMouseState lastMouse{};
  kvm::KeyboardReport lastKeyboard{};

  void sendAbsMouse(const kvm::AbsMouseState& state) override {
    mouseCalls++;
    lastMouse = state;
  }

  void sendKeyboard(const kvm::KeyboardReport& report) override {
    keyboardCalls++;
    lastKeyboard = report;
  }

  void releaseAll() override { releaseAllCalls++; }
};

class MockResponder : public kvm::IPacketResponder {
 public:
  int sendCalls = 0;
  std::vector<uint8_t> lastPayload;

  void sendBinary(const uint8_t* data, size_t len) override {
    sendCalls++;
    lastPayload.assign(data, data + len);
  }
};

void test_abs_mouse_valid_and_negative_wheel() {
  MockHidOutput hid;
  kvm::PacketHandler handler(hid);

  // buttons=0xFF (should mask to 0x07), x=0x1234 (4660), y=0x7FFF (32767), wheel=-3 (0xFD)
  const uint8_t pkt[] = {0x01, 0xFF, 0x34, 0x12, 0xFF, 0x7F, 0xFD};
  TEST_ASSERT_EQUAL(kvm::PacketResult::Ok, handler.handle(pkt, sizeof(pkt)));
  TEST_ASSERT_EQUAL_INT(1, hid.mouseCalls);
  TEST_ASSERT_EQUAL_UINT8(0x07, hid.lastMouse.buttons);
  TEST_ASSERT_EQUAL_UINT16(4660, hid.lastMouse.x);
  TEST_ASSERT_EQUAL_UINT16(32767, hid.lastMouse.y);
  TEST_ASSERT_EQUAL_INT8(-3, hid.lastMouse.wheel);
}

void test_abs_mouse_clamps_out_of_range_coords() {
  MockHidOutput hid;
  kvm::PacketHandler handler(hid);

  // x=65535 (0xFFFF), y=40000 (0x9C40) -> both clamped to 32767
  const uint8_t pkt[] = {0x01, 0x01, 0xFF, 0xFF, 0x40, 0x9C, 0x05};
  TEST_ASSERT_EQUAL(kvm::PacketResult::Ok, handler.handle(pkt, sizeof(pkt)));
  TEST_ASSERT_EQUAL_UINT16(32767, hid.lastMouse.x);
  TEST_ASSERT_EQUAL_UINT16(32767, hid.lastMouse.y);
  TEST_ASSERT_EQUAL_INT8(5, hid.lastMouse.wheel);
}

void test_keyboard_6kro_report() {
  MockHidOutput hid;
  kvm::PacketHandler handler(hid);

  // Ctrl+Alt+Del style: modifiers=0x05, reserved=0x99 (ignored), keys=[0x04, 0x05, 0, 0, 0, 0]
  const uint8_t pkt[] = {0x02, 0x05, 0x99, 0x04, 0x05, 0x00, 0x00, 0x00, 0x00};
  TEST_ASSERT_EQUAL(kvm::PacketResult::Ok, handler.handle(pkt, sizeof(pkt)));
  TEST_ASSERT_EQUAL_INT(1, hid.keyboardCalls);
  TEST_ASSERT_EQUAL_UINT8(0x05, hid.lastKeyboard.modifiers);
  TEST_ASSERT_EQUAL_UINT8(0x00, hid.lastKeyboard.reserved);
  TEST_ASSERT_EQUAL_UINT8(0x04, hid.lastKeyboard.keys[0]);
  TEST_ASSERT_EQUAL_UINT8(0x05, hid.lastKeyboard.keys[1]);
  TEST_ASSERT_EQUAL_UINT8(0x00, hid.lastKeyboard.keys[2]);
}

void test_release_all_packet() {
  MockHidOutput hid;
  kvm::PacketHandler handler(hid);

  const uint8_t pkt[] = {0x03};
  TEST_ASSERT_EQUAL(kvm::PacketResult::Ok, handler.handle(pkt, sizeof(pkt)));
  TEST_ASSERT_EQUAL_INT(1, hid.releaseAllCalls);
}

void test_ping_echoes_exact_payload() {
  MockHidOutput hid;
  MockResponder responder;
  kvm::PacketHandler handler(hid);

  const uint8_t pkt[] = {0x04, 0x11, 0x22, 0x33, 0x44};
  TEST_ASSERT_EQUAL(kvm::PacketResult::Ok, handler.handle(pkt, sizeof(pkt), &responder));
  TEST_ASSERT_EQUAL_INT(1, responder.sendCalls);
  TEST_ASSERT_EQUAL_UINT32(sizeof(pkt), responder.lastPayload.size());
  TEST_ASSERT_EQUAL_UINT8_ARRAY(pkt, responder.lastPayload.data(), sizeof(pkt));

  // Also safe when responder is null
  TEST_ASSERT_EQUAL(kvm::PacketResult::Ok, handler.handle(pkt, sizeof(pkt), nullptr));
}

void test_invalid_packets_do_not_trigger_hid() {
  MockHidOutput hid;
  MockResponder responder;
  kvm::PacketHandler handler(hid);

  TEST_ASSERT_EQUAL(kvm::PacketResult::EmptyPacket, handler.handle(nullptr, 0, &responder));

  const uint8_t shortMouse[] = {0x01, 0x00, 0x00};
  TEST_ASSERT_EQUAL(kvm::PacketResult::InvalidLength,
                    handler.handle(shortMouse, sizeof(shortMouse), &responder));

  const uint8_t shortKeyboard[] = {0x02, 0x00, 0x00, 0x04};
  TEST_ASSERT_EQUAL(kvm::PacketResult::InvalidLength,
                    handler.handle(shortKeyboard, sizeof(shortKeyboard), &responder));

  const uint8_t longRelease[] = {0x03, 0x00};
  TEST_ASSERT_EQUAL(kvm::PacketResult::InvalidLength,
                    handler.handle(longRelease, sizeof(longRelease), &responder));

  const uint8_t shortPing[] = {0x04, 0x01};
  TEST_ASSERT_EQUAL(kvm::PacketResult::InvalidLength,
                    handler.handle(shortPing, sizeof(shortPing), &responder));

  const uint8_t unknown[] = {0x99, 0x00};
  TEST_ASSERT_EQUAL(kvm::PacketResult::UnknownType,
                    handler.handle(unknown, sizeof(unknown), &responder));

  TEST_ASSERT_EQUAL_INT(0, hid.mouseCalls);
  TEST_ASSERT_EQUAL_INT(0, hid.keyboardCalls);
  TEST_ASSERT_EQUAL_INT(0, hid.releaseAllCalls);
  TEST_ASSERT_EQUAL_INT(0, responder.sendCalls);
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_abs_mouse_valid_and_negative_wheel);
  RUN_TEST(test_abs_mouse_clamps_out_of_range_coords);
  RUN_TEST(test_keyboard_6kro_report);
  RUN_TEST(test_release_all_packet);
  RUN_TEST(test_ping_echoes_exact_payload);
  RUN_TEST(test_invalid_packets_do_not_trigger_hid);
  return UNITY_END();
}
