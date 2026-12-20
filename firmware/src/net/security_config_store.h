#pragma once

#include <Arduino.h>

namespace kvm {

// 使用 ESP32 內建 NVS (Preferences) 持久化儲存管理／鍵鼠連線密碼與 TLS 憑證／私鑰。
class SecurityConfigStore {
 public:
  static constexpr size_t kMinAuthPassLen = 4;
  static constexpr size_t kMaxAuthPassLen = 63;
  static constexpr size_t kMaxPemLen = 6144;

  // 讀取目前生效的密碼（若 NVS 尚未自訂則回傳預設密碼）
  String loadAuthPassword() const;
  bool hasCustomAuthPassword() const;
  bool saveAuthPassword(const String& password) const;

  // 讀取／儲存／清除 TLS PEM 憑證與私鑰（寫入前會以 mbedTLS 驗證格式與配對）
  bool loadTlsCredentials(String& certPemOut, String& keyPemOut) const;
  bool hasTlsCredentials() const;
  bool saveTlsCredentials(const String& certPem, const String& keyPem, String& errOut) const;
  bool clearTlsCredentials() const;

  // 清除所有安全設定（恢復出廠預設）
  bool clearAll() const;
};

}  // namespace kvm
