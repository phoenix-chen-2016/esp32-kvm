#pragma once

// 所有 Wi-Fi (STA) 與自訂 AP 熱點帳號密碼皆透過設定頁面儲存於 ESP32 NVS，不寫入程式碼。
// 若需覆寫下列系統預設值，可複製本檔案為 firmware/include/config.h（已列於 .gitignore）。

// STA 連線逾時時間（毫秒）
#define WIFI_CONNECT_TIMEOUT_MS 10000

// 出廠預設 AP 熱點設定（僅於 NVS 尚未自訂 AP 或恢復出廠預設時使用，密碼須為 8..63 字元）
#define WIFI_AP_SSID "ESP32-KVM"
#define WIFI_AP_PASS "esp32kvm123"

// mDNS 主機名稱（可透過 http://esp32-kvm.local/ 設定，ws://esp32-kvm.local:81 連線）
#define MDNS_HOSTNAME "esp32-kvm"

// HTTP 設定頁面與 WebSocket 監聽埠
#define HTTP_SERVER_PORT 80
#define WS_SERVER_PORT 81

// 長按恢復出廠預設（清除 NVS STA 與自訂 AP）的按鍵（BOOT 鍵為 GPIO 0；設為 -1 可停用）
#define WIFI_RESET_BTN_PIN 0
#define WIFI_RESET_HOLD_MS 3000
