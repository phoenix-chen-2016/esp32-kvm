#include "security_config_store.h"

#include <Preferences.h>
#include <mbedtls/pk.h>
#include <mbedtls/x509_crt.h>

#include <memory>

#if __has_include("config.h")
#include "config.h"
#else
#include "config.example.h"
#endif

#ifndef KVM_DEFAULT_AUTH_PASS
#define KVM_DEFAULT_AUTH_PASS "esp32kvm123"
#endif

namespace kvm {

namespace {

constexpr const char* kNvsSecNamespace = "kvm_sec";
constexpr const char* kKeyAuthPass = "auth_pass";
constexpr const char* kKeyTlsCert = "tls_cert";
constexpr const char* kKeyTlsKey = "tls_key";

String normalizePem(const String& raw) {
  String out = raw;
  out.replace("\r\n", "\n");
  out.trim();
  if (!out.isEmpty()) {
    out += '\n';
  }
  return out;
}

bool readBlobAsString(Preferences& prefs, const char* key, String& out) {
  const size_t len = prefs.getBytesLength(key);
  if (len == 0 || len > SecurityConfigStore::kMaxPemLen) {
    return false;
  }
  out.reserve(len);
  std::unique_ptr<uint8_t[]> buf(new uint8_t[len]);
  if (!buf) {
    return false;
  }
  if (prefs.getBytes(key, buf.get(), len) != len) {
    return false;
  }
  out = "";
  out.concat(reinterpret_cast<const char*>(buf.get()), len);
  return true;
}

bool validatePemPair(const String& certPem, const String& keyPem, String& errOut) {
  if (certPem.isEmpty() || keyPem.isEmpty()) {
    errOut = "憑證與私鑰皆不可為空";
    return false;
  }
  if (certPem.length() > SecurityConfigStore::kMaxPemLen ||
      keyPem.length() > SecurityConfigStore::kMaxPemLen) {
    errOut = "憑證或私鑰大小超過限制（上限 6144 bytes）";
    return false;
  }

  mbedtls_x509_crt crt;
  mbedtls_pk_context pk;
  mbedtls_x509_crt_init(&crt);
  mbedtls_pk_init(&pk);

  bool ok = false;
  int ret = mbedtls_x509_crt_parse(&crt, reinterpret_cast<const unsigned char*>(certPem.c_str()),
                                   certPem.length() + 1);
  if (ret != 0) {
    errOut = "憑證 PEM 格式無效（mbedTLS 錯誤碼 " + String(ret) + "）";
  } else {
    ret = mbedtls_pk_parse_key(&pk, reinterpret_cast<const unsigned char*>(keyPem.c_str()),
                               keyPem.length() + 1, nullptr, 0);
    if (ret != 0) {
      errOut = "私鑰 PEM 格式無效或受密碼保護（mbedTLS 錯誤碼 " + String(ret) + "）";
    } else {
      ret = mbedtls_pk_check_pair(&crt.pk, &pk);
      if (ret != 0) {
        errOut = "憑證與私鑰不匹配（mbedTLS 錯誤碼 " + String(ret) + "）";
      } else {
        ok = true;
      }
    }
  }

  mbedtls_x509_crt_free(&crt);
  mbedtls_pk_free(&pk);
  return ok;
}

}  // namespace

String SecurityConfigStore::loadAuthPassword() const {
  Preferences prefs;
  if (!prefs.begin(kNvsSecNamespace, true)) {
    return String(KVM_DEFAULT_AUTH_PASS);
  }
  const String pass = prefs.getString(kKeyAuthPass, "");
  prefs.end();
  return pass.isEmpty() ? String(KVM_DEFAULT_AUTH_PASS) : pass;
}

bool SecurityConfigStore::hasCustomAuthPassword() const {
  Preferences prefs;
  if (!prefs.begin(kNvsSecNamespace, true)) {
    return false;
  }
  const bool exists = prefs.isKey(kKeyAuthPass);
  prefs.end();
  return exists;
}

bool SecurityConfigStore::saveAuthPassword(const String& password) const {
  if (password.length() < kMinAuthPassLen || password.length() > kMaxAuthPassLen) {
    return false;
  }
  Preferences prefs;
  if (!prefs.begin(kNvsSecNamespace, false)) {
    return false;
  }
  const bool ok = (prefs.putString(kKeyAuthPass, password) > 0);
  prefs.end();
  return ok;
}

bool SecurityConfigStore::loadTlsCredentials(String& certPemOut, String& keyPemOut) const {
  Preferences prefs;
  if (!prefs.begin(kNvsSecNamespace, true)) {
    return false;
  }
  String cert;
  String key;
  const bool ok = readBlobAsString(prefs, kKeyTlsCert, cert) &&
                  readBlobAsString(prefs, kKeyTlsKey, key);
  prefs.end();
  if (!ok) {
    return false;
  }
  certPemOut = cert;
  keyPemOut = key;
  return true;
}

bool SecurityConfigStore::hasTlsCredentials() const {
  Preferences prefs;
  if (!prefs.begin(kNvsSecNamespace, true)) {
    return false;
  }
  const size_t certLen = prefs.getBytesLength(kKeyTlsCert);
  const size_t keyLen = prefs.getBytesLength(kKeyTlsKey);
  prefs.end();
  return certLen > 0 && keyLen > 0;
}

bool SecurityConfigStore::saveTlsCredentials(const String& certPem, const String& keyPem,
                                             String& errOut) const {
  const String normCert = normalizePem(certPem);
  const String normKey = normalizePem(keyPem);
  if (!validatePemPair(normCert, normKey, errOut)) {
    return false;
  }

  Preferences prefs;
  if (!prefs.begin(kNvsSecNamespace, false)) {
    errOut = "無法開啟 NVS 儲存區";
    return false;
  }

  const size_t certWritten = prefs.putBytes(kKeyTlsCert, normCert.c_str(), normCert.length());
  const size_t keyWritten = prefs.putBytes(kKeyTlsKey, normKey.c_str(), normKey.length());
  prefs.end();

  if (certWritten != normCert.length() || keyWritten != normKey.length()) {
    errOut = "寫入憑證或私鑰至 NVS 失敗（空間不足）";
    return false;
  }
  return true;
}

bool SecurityConfigStore::clearTlsCredentials() const {
  Preferences prefs;
  if (!prefs.begin(kNvsSecNamespace, false)) {
    return false;
  }
  prefs.remove(kKeyTlsCert);
  prefs.remove(kKeyTlsKey);
  prefs.end();
  return true;
}

bool SecurityConfigStore::clearAll() const {
  Preferences prefs;
  if (!prefs.begin(kNvsSecNamespace, false)) {
    return false;
  }
  const bool ok = prefs.clear();
  prefs.end();
  return ok;
}

}  // namespace kvm
