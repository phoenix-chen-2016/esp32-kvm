#include <unity.h>

#include <cstring>
#include <vector>

#include "auth_hmac.h"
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

void test_hmac_sha256_rfc4231_case2() {
  // RFC 4231 Test Case 2: key = "Jefe", data = "what do ya want for nothing?"
  const char* key = "Jefe";
  const char* data = "what do ya want for nothing?";
  const uint8_t expected[32] = {
      0x5b, 0xdc, 0xc1, 0x46, 0xbf, 0x60, 0x75, 0x4e, 0x6a, 0x04, 0x24, 0x26, 0x08, 0x95, 0x75,
      0xc7, 0x5a, 0x00, 0x3f, 0x08, 0x9d, 0x27, 0x39, 0x83, 0x9d, 0xec, 0x58, 0xb9, 0x64, 0xec,
      0x38, 0x43,
  };
  uint8_t digest[kvm::kAuthDigestSize];
  kvm::hmacSha256(reinterpret_cast<const uint8_t*>(key), std::strlen(key),
                  reinterpret_cast<const uint8_t*>(data), std::strlen(data), digest);
  TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, digest, sizeof(expected));
}

void test_auth_challenge_response_roundtrip() {
  const uint8_t nonce[kvm::kAuthNonceSize] = {
      0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77,
      0x88, 0x99, 0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff,
  };
  uint8_t challenge[kvm::kAuthChallengePacketSize];
  kvm::buildAuthChallengePacket(nonce, challenge);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(kvm::PacketType::AuthChallenge), challenge[0]);
  TEST_ASSERT_EQUAL_UINT8_ARRAY(nonce, challenge + 1, kvm::kAuthNonceSize);

  const char* password = "esp32kvm123";
  uint8_t response[kvm::kAuthResponsePacketSize];
  response[0] = static_cast<uint8_t>(kvm::PacketType::AuthResponse);
  kvm::hmacSha256(reinterpret_cast<const uint8_t*>(password), std::strlen(password), nonce,
                  sizeof(nonce), response + 1);

  TEST_ASSERT_TRUE(kvm::verifyAuthResponsePacket(
      response, sizeof(response), reinterpret_cast<const uint8_t*>(password),
      std::strlen(password), nonce));

  // Wrong password must fail
  const char* wrongPass = "esp32kvm124";
  TEST_ASSERT_FALSE(kvm::verifyAuthResponsePacket(
      response, sizeof(response), reinterpret_cast<const uint8_t*>(wrongPass),
      std::strlen(wrongPass), nonce));

  // Tampered digest must fail
  response[10] ^= 0x01;
  TEST_ASSERT_FALSE(kvm::verifyAuthResponsePacket(
      response, sizeof(response), reinterpret_cast<const uint8_t*>(password),
      std::strlen(password), nonce));

  // Result packet encoding
  uint8_t result[kvm::kAuthResultPacketSize];
  kvm::buildAuthResultPacket(kvm::AuthStatus::Superseded, result);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(kvm::PacketType::AuthResult), result[0]);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(kvm::AuthStatus::Superseded), result[1]);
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
  RUN_TEST(test_hmac_sha256_rfc4231_case2);
  RUN_TEST(test_auth_challenge_response_roundtrip);
  return UNITY_END();
}
