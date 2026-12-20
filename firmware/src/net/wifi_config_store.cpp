#include "wifi_config_store.h"

#include <Preferences.h>

namespace kvm {

namespace {
constexpr const char* kNvsNamespace = "kvm_wifi";
constexpr const char* kKeyStaSsid = "ssid";
constexpr const char* kKeyStaPass = "pass";
constexpr const char* kKeyApSsid = "ap_ssid";
constexpr const char* kKeyApPass = "ap_pass";
constexpr const char* kKeyMode = "mode";
}  // namespace

WifiBootMode WifiConfigStore::loadMode() const {
  Preferences prefs;
  if (!prefs.begin(kNvsNamespace, true)) {
    return WifiBootMode::kSta;
  }

  const uint8_t raw = prefs.getUChar(kKeyMode, static_cast<uint8_t>(WifiBootMode::kSta));
  prefs.end();
  return (raw == static_cast<uint8_t>(WifiBootMode::kAp)) ? WifiBootMode::kAp : WifiBootMode::kSta;
}

bool WifiConfigStore::saveMode(WifiBootMode mode) const {
  Preferences prefs;
  if (!prefs.begin(kNvsNamespace, false)) {
    return false;
  }

  const bool ok = (prefs.putUChar(kKeyMode, static_cast<uint8_t>(mode)) > 0);
  prefs.end();
  return ok;
}

bool WifiConfigStore::loadSta(WifiCredentials& out) const {
  Preferences prefs;
  if (!prefs.begin(kNvsNamespace, true)) {
    return false;
  }

  const String ssid = prefs.getString(kKeyStaSsid, "");
  const String pass = prefs.getString(kKeyStaPass, "");
  prefs.end();

  if (ssid.isEmpty()) {
    return false;
  }

  out.ssid = ssid;
  out.password = pass;
  return true;
}

bool WifiConfigStore::saveSta(const String& ssid, const String& password) const {
  if (ssid.isEmpty() || ssid.length() > kMaxSsidLen || password.length() > kMaxPassLen) {
    return false;
  }

  Preferences prefs;
  if (!prefs.begin(kNvsNamespace, false)) {
    return false;
  }

  bool ok = (prefs.putString(kKeyStaSsid, ssid) > 0);
  if (ok) {
    if (password.isEmpty()) {
      prefs.remove(kKeyStaPass);
    } else {
      ok = (prefs.putString(kKeyStaPass, password) > 0);
    }
  }
  prefs.end();
  return ok;
}

bool WifiConfigStore::clearSta() const {
  Preferences prefs;
  if (!prefs.begin(kNvsNamespace, false)) {
    return false;
  }

  prefs.remove(kKeyStaSsid);
  prefs.remove(kKeyStaPass);
  prefs.end();
  return true;
}

bool WifiConfigStore::loadAp(WifiCredentials& out) const {
  Preferences prefs;
  if (!prefs.begin(kNvsNamespace, true)) {
    return false;
  }

  const String ssid = prefs.getString(kKeyApSsid, "");
  const String pass = prefs.getString(kKeyApPass, "");
  prefs.end();

  if (ssid.isEmpty()) {
    return false;
  }

  out.ssid = ssid;
  out.password = pass;
  return true;
}

bool WifiConfigStore::saveAp(const String& ssid, const String& password) const {
  if (ssid.isEmpty() || ssid.length() > kMaxSsidLen) {
    return false;
  }
  // AP 密碼不可留空，須符合 WPA2 長度要求（8..63 bytes）。
  if (password.length() < kMinApPassLen || password.length() > kMaxPassLen) {
    return false;
  }

  Preferences prefs;
  if (!prefs.begin(kNvsNamespace, false)) {
    return false;
  }

  const bool ok =
      (prefs.putString(kKeyApSsid, ssid) > 0) && (prefs.putString(kKeyApPass, password) > 0);
  prefs.end();
  return ok;
}

bool WifiConfigStore::clearAp() const {
  Preferences prefs;
  if (!prefs.begin(kNvsNamespace, false)) {
    return false;
  }

  prefs.remove(kKeyApSsid);
  prefs.remove(kKeyApPass);
  prefs.end();
  return true;
}

bool WifiConfigStore::clearAll() const {
  bool ok = true;
  {
    Preferences prefs;
    if (!prefs.begin(kNvsNamespace, false)) {
      return false;
    }
    ok = prefs.clear();
    prefs.end();
  }
  {
    Preferences secPrefs;
    if (secPrefs.begin("kvm_sec", false)) {
      secPrefs.clear();
      secPrefs.end();
    }
  }
  return ok;
}

}  // namespace kvm
