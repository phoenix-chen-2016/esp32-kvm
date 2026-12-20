#pragma once

#include <cstddef>
#include <cstdint>

#include "protocol.h"

namespace kvm {

// 計算 SHA-256（輸出 32 bytes）
void sha256(const uint8_t* data, size_t len, uint8_t out[kAuthDigestSize]);

// 計算 HMAC-SHA256(key, data)（輸出 32 bytes）
void hmacSha256(const uint8_t* key, size_t keyLen, const uint8_t* data, size_t dataLen,
                uint8_t out[kAuthDigestSize]);

// 常數時間比對，避免 timing attack
bool constantTimeEqual(const uint8_t* a, const uint8_t* b, size_t len);

// 組裝 AuthChallenge 封包：[0x10, nonce[16]]
void buildAuthChallengePacket(const uint8_t nonce[kAuthNonceSize],
                              uint8_t out[kAuthChallengePacketSize]);

// 組裝 AuthResult 封包：[0x12, status]
void buildAuthResultPacket(AuthStatus status, uint8_t out[kAuthResultPacketSize]);

// 驗證收到的 AuthResponse 封包是否符合 HMAC-SHA256(password, nonce)
bool verifyAuthResponsePacket(const uint8_t* packet, size_t packetLen,
                              const uint8_t* password, size_t passwordLen,
                              const uint8_t nonce[kAuthNonceSize]);

}  // namespace kvm
