# ESP32-S3 Web KVM

一套免額外單板電腦（SBC）的輕量 **網頁版 KVM**：
- **影像端**：透過 USB HDMI 影像擷取卡接入主控電腦，在瀏覽器中以低延遲顯示目標主機畫面（支援平滑／銳利／真 1:1 實體像素縮放與截圖）。
- **控制端**：瀏覽器擷取鍵盤（6-KRO）與滑鼠（絕對座標 `0..32767`）事件，透過 **Wi-Fi Binary WebSocket** 傳送給 ESP32-S3。
- **輸出端**：ESP32-S3 透過原生 **USB OTG HID** 模擬有線 USB 鍵盤與絕對座標滑鼠，目標主機（Windows / Linux / Raspberry Pi / BIOS）完全免驅動。
- **網路設定頁**：內建 Port 80 設定頁與 Captive Portal，支援掃描 Wi-Fi、設定 STA 與自訂 AP 密碼、切換開機模式（STA / 固定 AP），所有憑證皆存於 ESP32 NVS，不寫入程式碼。

---

## 系統架構

```text
[目標主機 / Raspberry Pi / BIOS]
   │  HDMI 輸出                         ▲ USB (Native OTG HID: 鍵盤 + 絕對座標滑鼠)
   ▼                                    │
[USB HDMI 影像擷取卡]                [ESP32-S3]
   │  USB (UVC)                         ▲ Wi-Fi (Binary WebSocket :81 / HTTP 設定頁 :80)
   ▼                                    │
[主控電腦瀏覽器 (http://kvm.localhost:8765)]
  - getUserMedia() 顯示即時畫面
  - 扣除黑邊換算絕對座標 (0..32767) + KeyboardEvent.code 轉 USB HID Usage ID
```

---

## 硬體需求

- **ESP32-S3 開發板**（具原生 USB OTG 介面；建議雙 USB 口板子：`UART` 供燒錄與除錯，`USB/OTG` 接目標主機模擬鍵鼠）
- **USB HDMI 影像擷取卡**（支援標準 UVC，瀏覽器可透過 `getUserMedia` 讀取）
- **主控電腦**（Chrome / Edge 等支援 ES Modules 與 WebSocket 的瀏覽器）

---

## 快速開始

### 1. 編譯並燒錄韌體

需先安裝 [PlatformIO](https://platformio.org/)，將 ESP32-S3 的 `UART` 口接上電腦後執行：

```bash
cd firmware
pio run -e esp32s3 -t upload
```

> 若需自訂預設 AP 名稱、mDNS 主機名稱或埠號，可複製 `firmware/include/config.example.h` 為 `firmware/include/config.h`（已列於 `.gitignore`）。Wi-Fi 帳號密碼皆由設定頁存入 NVS，不需要寫進 `config.h`。

### 2. 設定 Wi-Fi / AP（ESP32-S3 設定頁）

1. **首次開機（NVS 無設定時）**：ESP32-S3 會自動開啟預設熱點：
   - SSID：`ESP32-KVM`
   - 預設密碼：`esp32kvm123`
2. 連上該熱點後，瀏覽器會透過 Captive Portal 自動導向設定頁（或手動開啟 `http://192.168.4.1/`）。
3. 在設定頁可完成以下設定（所有變更採「**儲存歸儲存、重開歸重開**」）：
   - **啟動模式**：選擇 **Wi-Fi 模式（STA）**（連不上自動切回 AP）或 **固定熱點模式（AP）**（開機直接開熱點，保留已存 STA 設定）。
   - **連線至 Wi-Fi（STA）**：掃描附近 Wi-Fi 並儲存 SSID 與密碼至 NVS。
   - **本機熱點設定（AP）**：自訂 AP 名稱與密碼（必填 8–63 字元）。
   - 點擊「**重新啟動 ESP32-S3（套用新設定）**」後生效。
4. 連上路由器後，平時也可直接開啟 `http://esp32-kvm.local/`（或裝置 IP）修改設定。
5. **忘記密碼／恢復出廠預設**：長按開發板上的 **BOOT 鍵（GPIO 0）3 秒**，即可清除 NVS 內的 STA 與自訂 AP 設定並重啟回預設熱點。

### 3. 開啟本機 KVM 控制介面

瀏覽器需在安全上下文（`localhost` / `*.localhost` / `127.0.0.1`）才能存取 USB 影像擷取卡。於專案根目錄啟動本機靜態伺服器：

```bash
python -m http.server 8765 --directory web --bind 127.0.0.1
```

在瀏覽器開啟：
- **KVM 主控頁面**：`http://kvm.localhost:8765/`（或 `http://127.0.0.1:8765/`）
- **WebSocket 連線位址**：
  - STA 模式：`ws://esp32-kvm.local:81`（或 `ws://<ESP32-IP>:81`）
  - AP 模式：`ws://192.168.4.1:81`

最後將 ESP32-S3 的 `USB/OTG` 口接上目標主機，即可開始控制。

---

## 通訊協定（Binary WebSocket）

為避免高頻滑鼠事件產生 JSON 解析延遲，WebSocket（Port `81`）採用精簡 Binary 封包：

| Packet Type | 名稱 | 長度 | 格式說明 |
| :--- | :--- | :--- | :--- |
| `0x01` | **Absolute Mouse** | 7 bytes | `[0x01, buttons, x_lo, x_hi, y_lo, y_hi, wheel]`<br>`buttons`：bit0=左鍵, bit1=右鍵, bit2=中鍵；`x, y`：`uint16` Little-Endian (`0..32767`)；`wheel`：`int8` (`-127..127`) |
| `0x02` | **Keyboard (6-KRO)** | 9 bytes | `[0x02, modifiers, 0x00, k0, k1, k2, k3, k4, k5]`<br>標準 USB HID Boot Keyboard Report，不受輸入法影響 |
| `0x03` | **Release All** | 1 byte | `[0x03]` 強制釋放所有鍵盤與滑鼠按鍵（失焦、斷線防卡鍵） |
| `0x04` | **Ping / Pong** | 5 bytes | `[0x04, t0, t1, t2, t3]` 供前端量測 RTT 延遲 |

---

## 專案結構

```text
esp32-kvm/
├── README.md
├── web/                                # 瀏覽器 KVM 前端（原生 ES Modules，零建置工具）
│   ├── index.html
│   ├── css/style.css
│   ├── js/
│   │   ├── app.js                      # 入口點：串接影像、連線與鍵鼠模組
│   │   ├── video_capture.js            # USB 影像擷取、縮放模式與截圖
│   │   ├── protocol.js                 # Binary 封包編碼
│   │   ├── ws_client.js                # WebSocket 連線與 RTT 量測
│   │   ├── hid_keymap.js               # KeyboardEvent.code → USB HID Usage ID
│   │   ├── input_mouse.js              # 黑邊扣除與 0..32767 絕對座標換算
│   │   └── input_keyboard.js           # 6-KRO 狀態追蹤、快捷鍵與失焦防卡鍵
│   └── test/                           # Node.js 內建 node --test 單元測試
└── firmware/                           # PlatformIO 專案（ESP32-S3 + native 測試）
    ├── platformio.ini
    ├── include/config.example.h        # 系統預設參數範本（不含任何 Wi-Fi 密碼）
    ├── lib/kvm_protocol/               # 純 C++ 協定解析模組（可本機單元測試）
    ├── src/
    │   ├── main.cpp                    # 精簡入口：初始化與串接各模組
    │   ├── hid/
    │   │   ├── hid_abs_mouse.h/.cpp    # 自訂 USB HID 絕對座標滑鼠 (0..32767)
    │   │   └── hid_manager.h/.cpp      # 整合鍵盤 + 絕對座標滑鼠與 releaseAll()
    │   └── net/
    │       ├── wifi_config_store.h/.cpp # NVS (Preferences) 儲存 STA / AP / 啟動模式
    │       ├── wifi_manager.h/.cpp     # STA / AP Fallback、mDNS 與 BOOT 鍵重置
    │       ├── config_portal.h/.cpp    # Port 80 設定頁與 AP 模式 Captive Portal
    │       └── ws_server.h/.cpp        # WebSocket Server (:81) 與斷線防卡鍵
    └── test/test_packet_handler/       # PlatformIO Unity 本機單元測試
```

---

## 執行單元測試

核心協定與前端邏輯皆可免接硬體直接在本機測試：

```bash
# 韌體協定層單元測試（PlatformIO Native + Unity）
cd firmware
pio test -e native

# 前端單元測試（Node.js 內建 test runner，零外部依賴）
node --test web/test/
```

---

## License

本專案採用 [MIT License](LICENSE) 授權。
