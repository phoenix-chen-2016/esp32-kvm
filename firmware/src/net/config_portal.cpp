#include "config_portal.h"

#include <WiFi.h>
#include <algorithm>
#include <vector>

#if __has_include("config.h")
#include "config.h"
#else
#include "config.example.h"
#endif

namespace kvm {

namespace {

constexpr byte kDnsPort = 53;
constexpr unsigned long kRestartDelayMs = 800;

struct ScannedNetwork {
  String ssid;
  int32_t rssi;
  bool secure;
};

const char kIndexHtml[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="zh-Hant">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>ESP32-S3 KVM 網路設定</title>
<style>
  :root {
    --bg: #0f1117; --card: #1a1d27; --border: #2c3142;
    --text: #e6e8ef; --muted: #9aa0b4; --accent: #3b82f6;
    --accent-hover: #2563eb; --danger: #dc2626; --warn: #d97706;
  }
  * { box-sizing: border-box; }
  body {
    margin: 0; padding: 20px 14px; font-family: system-ui, -apple-system, sans-serif;
    background: var(--bg); color: var(--text); line-height: 1.5;
  }
  .wrap { max-width: 480px; margin: 0 auto; display: flex; flex-direction: column; gap: 16px; }
  h1 { margin: 0; font-size: 1.3rem; }
  .sub { margin: 2px 0 0; color: var(--muted); font-size: 0.88rem; }
  .card {
    background: var(--card); border: 1px solid var(--border);
    border-radius: 12px; padding: 16px;
  }
  .card h2 { margin: 0 0 12px; font-size: 1rem; }
  .grid { display: grid; grid-template-columns: 100px 1fr; gap: 6px 10px; font-size: 0.9rem; }
  .k { color: var(--muted); }
  .v { word-break: break-all; font-family: ui-monospace, monospace; font-size: 0.86rem; }
  .badge {
    display: inline-block; padding: 1px 8px; border-radius: 999px;
    font-size: 0.78rem; font-weight: 600;
  }
  .badge-sta { background: rgba(34,197,94,.18); color: #4ade80; }
  .badge-ap { background: rgba(245,158,11,.18); color: #fbbf24; }
  .badge-muted { background: rgba(154,160,180,.16); color: #cbd5e1; }
  .inline-badge { margin-left: 6px; vertical-align: middle; }
  label { display: block; font-size: 0.86rem; color: var(--muted); margin: 10px 0 4px; }
  input[type=text], input[type=password] {
    width: 100%; padding: 10px 12px; border-radius: 8px;
    border: 1px solid var(--border); background: var(--bg); color: var(--text);
    font-size: 0.95rem;
  }
  .pw-row { display: flex; gap: 8px; }
  .pw-row input { flex: 1; }
  button {
    cursor: pointer; border: 1px solid var(--border); border-radius: 8px;
    padding: 10px 14px; font-size: 0.92rem; font-weight: 600;
    background: #252a3a; color: var(--text);
  }
  button:hover { background: #2f364b; }
  button:disabled { opacity: 0.55; cursor: not-allowed; }
  .btn-primary { width: 100%; margin-top: 14px; background: var(--accent); border-color: var(--accent); }
  .btn-primary:hover { background: var(--accent-hover); }
  .btn-warn { width: 100%; background: transparent; border-color: var(--warn); color: #fbbf24; }
  .btn-warn:hover { background: rgba(217,119,6,.15); }
  .btn-danger { width: 100%; margin-top: 10px; background: transparent; border-color: var(--danger); color: #f87171; }
  .btn-danger:hover { background: rgba(220,38,38,.15); }
  .row-between { display: flex; justify-content: space-between; align-items: center; gap: 8px; }
  .scan-list {
    margin-top: 10px; max-height: 210px; overflow-y: auto;
    border: 1px solid var(--border); border-radius: 8px; display: none;
  }
  .scan-item {
    display: flex; justify-content: space-between; align-items: center;
    padding: 9px 12px; border-bottom: 1px solid var(--border); cursor: pointer;
    font-size: 0.9rem;
  }
  .scan-item:last-child { border-bottom: none; }
  .scan-item:hover { background: #252a3a; }
  .rssi { color: var(--muted); font-size: 0.8rem; font-family: ui-monospace, monospace; }
  .msg {
    margin-top: 12px; padding: 10px 12px; border-radius: 8px;
    font-size: 0.88rem; display: none;
  }
  .msg-ok { background: rgba(34,197,94,.15); color: #86efac; border: 1px solid rgba(34,197,94,.35); }
  .msg-err { background: rgba(220,38,38,.15); color: #fca5a5; border: 1px solid rgba(220,38,38,.35); }
  .hint { color: var(--muted); font-size: 0.8rem; margin: 10px 0 0; }
  .radio-group { display: flex; flex-direction: column; gap: 8px; }
  .radio-opt {
    display: flex; align-items: flex-start; gap: 10px; padding: 10px 12px;
    border: 1px solid var(--border); border-radius: 8px; cursor: pointer;
    background: var(--bg); margin: 0; color: var(--text);
  }
  .radio-opt input { margin-top: 3px; accent-color: var(--accent); }
  .radio-title { font-size: 0.92rem; font-weight: 600; display: block; }
  .radio-desc { font-size: 0.8rem; color: var(--muted); display: block; }
</style>
</head>
<body>
<div class="wrap">
  <div>
    <h1>ESP32-S3 KVM 網路設定</h1>
    <p class="sub">所有 Wi-Fi 與 AP 熱點設定皆儲存於裝置 NVS，不寫入程式碼。</p>
  </div>

  <div class="card">
    <h2>目前狀態</h2>
    <div class="grid">
      <div class="k">目前運行</div><div class="v" id="st-mode">讀取中...</div>
      <div class="k">開機模式</div><div class="v" id="st-boot-mode">-</div>
      <div class="k">IP 位址</div><div class="v" id="st-ip">-</div>
      <div class="k">WebSocket</div><div class="v" id="st-ws">-</div>
      <div class="k">Wi-Fi (STA)</div><div class="v" id="st-sta">-</div>
      <div class="k">本機 AP 熱點</div><div class="v" id="st-ap">-</div>
    </div>
  </div>

  <div class="card">
    <h2>啟動模式（Wi-Fi / AP）</h2>
    <form id="mode-form">
      <div class="radio-group">
        <label class="radio-opt">
          <input type="radio" name="bootMode" value="sta" id="mode-sta">
          <span>
            <span class="radio-title">Wi-Fi 模式（STA）</span>
            <span class="radio-desc">開機優先連線至外部 Wi-Fi；若未設定或連不上則自動切回 AP 熱點。</span>
          </span>
        </label>
        <label class="radio-opt">
          <input type="radio" name="bootMode" value="ap" id="mode-ap">
          <span>
            <span class="radio-title">固定熱點模式（AP）</span>
            <span class="radio-desc">開機直接開啟自己的 AP 熱點，不連線外部 Wi-Fi（仍保留已存的 STA 設定）。</span>
          </span>
        </label>
      </div>
      <button type="submit" class="btn-primary" id="btn-save-mode">儲存啟動模式</button>
    </form>
    <div class="msg" id="mode-msg"></div>
  </div>

  <div class="card">
    <div class="row-between">
      <h2 style="margin:0">連線至 Wi-Fi（STA）</h2>
      <button type="button" id="btn-scan">掃描附近 Wi-Fi</button>
    </div>
    <div class="scan-list" id="scan-list"></div>

    <form id="sta-form">
      <label for="sta-ssid">Wi-Fi 名稱 (SSID)</label>
      <input id="sta-ssid" name="ssid" type="text" maxlength="32" required autocomplete="off" placeholder="輸入或從上方掃描選擇">

      <label for="sta-pass">Wi-Fi 密碼（開放網路可留空）<span id="sta-pass-badge"></span></label>
      <div class="pw-row">
        <input id="sta-pass" name="password" type="password" maxlength="63" autocomplete="new-password" placeholder="輸入 Wi-Fi 密碼">
        <button type="button" data-toggle="sta-pass">顯示</button>
      </div>

      <button type="submit" class="btn-primary" id="btn-save-sta">儲存 Wi-Fi (STA) 設定</button>
    </form>
    <div class="msg" id="sta-msg"></div>
  </div>

  <div class="card">
    <h2>本機熱點設定（AP 模式）</h2>
    <form id="ap-form">
      <label for="ap-ssid">AP 熱點名稱 (SSID)</label>
      <input id="ap-ssid" name="ssid" type="text" maxlength="32" required autocomplete="off" placeholder="例如 ESP32-KVM">

      <label for="ap-pass">AP 熱點密碼（8–63 字元）<span id="ap-pass-badge"></span></label>
      <div class="pw-row">
        <input id="ap-pass" name="password" type="password" maxlength="63" autocomplete="new-password" placeholder="輸入至少 8 碼密碼">
        <button type="button" data-toggle="ap-pass">顯示</button>
      </div>

      <button type="submit" class="btn-primary" id="btn-save-ap">儲存 AP 熱點設定</button>
    </form>
    <p class="hint">當無法連上外部 Wi-Fi 時，ESP32-S3 會開啟此熱點供您連線與設定。</p>
    <div class="msg" id="ap-msg"></div>
  </div>

  <div class="card">
    <h2>套用與重置</h2>
    <button type="button" class="btn-primary" style="margin-top:0" id="btn-reboot">重新啟動 ESP32-S3（套用新設定）</button>
    <button type="button" class="btn-warn" style="margin-top:10px" id="btn-clear-sta">清除 Wi-Fi (STA) 設定</button>
    <button type="button" class="btn-danger" id="btn-factory-reset">恢復出廠預設（清除 STA 與自訂 AP）</button>
    <p class="hint">所有儲存與清除動作會先寫入 NVS，點擊「重新啟動」後才會切換網路生效。若忘記密碼，亦可長按開發板上的 <b>BOOT</b> 鍵 3 秒恢復出廠預設。</p>
    <div class="msg" id="reset-msg"></div>
  </div>
</div>

<script>
const $ = (id) => document.getElementById(id);

function showMsg(boxId, text, ok) {
  const box = $(boxId);
  box.textContent = text;
  box.className = 'msg ' + (ok ? 'msg-ok' : 'msg-err');
  box.style.display = 'block';
}

document.querySelectorAll('[data-toggle]').forEach((btn) => {
  btn.addEventListener('click', () => {
    const input = $(btn.getAttribute('data-toggle'));
    const isPw = input.type === 'password';
    input.type = isPw ? 'text' : 'password';
    btn.textContent = isPw ? '隱藏' : '顯示';
  });
});

function setBadge(el, text, cls) {
  el.textContent = '';
  const span = document.createElement('span');
  span.className = 'badge inline-badge ' + cls;
  span.textContent = text;
  el.appendChild(span);
}

function setAllButtonsDisabled(disabled) {
  document.querySelectorAll('button').forEach((b) => { b.disabled = disabled; });
}

function waitForReconnect(msgBoxId) {
  setAllButtonsDisabled(true);
  let tries = 0;
  const maxTries = 20;
  const timer = setInterval(async () => {
    tries++;
    try {
      const res = await fetch('/api/status', { cache: 'no-store' });
      if (res.ok) {
        clearInterval(timer);
        setAllButtonsDisabled(false);
        await loadStatus();
        showMsg(msgBoxId, 'ESP32-S3 已重新連線並更新狀態！', true);
      }
    } catch (_) {
      if (tries >= maxTries) {
        clearInterval(timer);
        setAllButtonsDisabled(false);
        showMsg(msgBoxId, '裝置可能已切換至其他 Wi-Fi 或 AP 熱點，請確認連線後手動重新整理。', false);
      }
    }
  }, 1500);
}

async function loadStatus() {
  try {
    const res = await fetch('/api/status', { cache: 'no-store' });
    const d = await res.json();
    const modeEl = $('st-mode');
    modeEl.textContent = '';
    const badge = document.createElement('span');
    badge.className = 'badge ' + (d.mode === 'STA' ? 'badge-sta' : 'badge-ap');
    badge.textContent = d.mode === 'STA' ? 'STA 已連線' : ('AP 熱點 (' + d.apSsid + ')');
    modeEl.appendChild(badge);

    $('st-boot-mode').textContent = d.bootMode === 'ap' ? '固定熱點模式 (AP)' : 'Wi-Fi 模式 (STA)';
    $('mode-ap').checked = (d.bootMode === 'ap');
    $('mode-sta').checked = (d.bootMode !== 'ap');

    $('st-ip').textContent = d.ip;
    $('st-ws').textContent = 'ws://' + d.ip + ':' + d.wsPort + '  (ws://' + d.hostname + '.local:' + d.wsPort + ')';

    const staEl = $('st-sta');
    staEl.textContent = d.savedStaSsid ? (d.savedStaSsid + (d.rssi ? ' (' + d.rssi + ' dBm)' : '')) : '（未設定）';
    if (d.savedStaSsid) {
      const sb = document.createElement('span');
      sb.className = 'badge inline-badge ' + (d.staHasPass ? 'badge-sta' : 'badge-muted');
      sb.textContent = d.staHasPass ? '已設定密碼' : '無密碼';
      staEl.appendChild(sb);
    }

    const apEl = $('st-ap');
    apEl.textContent = d.apSsid;
    const ab = document.createElement('span');
    ab.className = 'badge inline-badge ' + (d.apCustomPass ? 'badge-sta' : 'badge-ap');
    ab.textContent = d.apCustomPass ? '已自訂密碼' : '出廠預設密碼';
    apEl.appendChild(ab);

    if (d.staHasPass) {
      setBadge($('sta-pass-badge'), '已設定密碼', 'badge-sta');
      $('sta-pass').placeholder = '已儲存密碼（重新輸入可覆蓋）';
    } else {
      setBadge($('sta-pass-badge'), d.savedStaSsid ? '目前無密碼' : '尚未設定', 'badge-muted');
      $('sta-pass').placeholder = '輸入 Wi-Fi 密碼';
    }

    if (d.apCustomPass) {
      setBadge($('ap-pass-badge'), '已自訂密碼', 'badge-sta');
      $('ap-pass').placeholder = '已自訂密碼（留空維持原密碼，或輸入新密碼）';
    } else {
      setBadge($('ap-pass-badge'), '出廠預設密碼', 'badge-ap');
      $('ap-pass').placeholder = '目前為出廠預設密碼（輸入 8–63 碼自訂）';
    }

    if (!$('sta-ssid').value) $('sta-ssid').value = d.savedStaSsid || '';
    if (!$('ap-ssid').value) $('ap-ssid').value = d.apSsid || '';
  } catch (e) {
    $('st-mode').textContent = '讀取失敗';
  }
}

$('btn-scan').addEventListener('click', async () => {
  const btn = $('btn-scan');
  const list = $('scan-list');
  btn.disabled = true;
  btn.textContent = '掃描中...';
  try {
    const res = await fetch('/api/scan');
    const data = await res.json();
    list.textContent = '';
    if (!data.networks || data.networks.length === 0) {
      const empty = document.createElement('div');
      empty.className = 'scan-item';
      empty.textContent = '未掃描到任何 Wi-Fi 網路';
      list.appendChild(empty);
    } else {
      data.networks.forEach((net) => {
        const item = document.createElement('div');
        item.className = 'scan-item';
        const name = document.createElement('span');
        name.textContent = (net.secure ? '🔒 ' : '🔓 ') + net.ssid;
        const rssi = document.createElement('span');
        rssi.className = 'rssi';
        rssi.textContent = net.rssi + ' dBm';
        item.appendChild(name);
        item.appendChild(rssi);
        item.addEventListener('click', () => {
          $('sta-ssid').value = net.ssid;
          $('sta-pass').focus();
        });
        list.appendChild(item);
      });
    }
    list.style.display = 'block';
  } catch (e) {
    showMsg('sta-msg', '掃描失敗：' + e.message, false);
  } finally {
    btn.disabled = false;
    btn.textContent = '掃描附近 Wi-Fi';
  }
});

$('mode-form').addEventListener('submit', async (ev) => {
  ev.preventDefault();
  const btn = $('btn-save-mode');
  const selected = $('mode-ap').checked ? 'ap' : 'sta';
  btn.disabled = true;
  try {
    const body = new URLSearchParams({ mode: selected });
    const res = await fetch('/api/mode', {
      method: 'POST',
      headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
      body
    });
    const data = await res.json();
    showMsg('mode-msg', data.message || (data.ok ? '啟動模式已儲存至 NVS' : '儲存失敗'), !!data.ok);
    if (data.ok) {
      await loadStatus();
    }
  } catch (e) {
    showMsg('mode-msg', '傳送失敗：' + e.message, false);
  } finally {
    btn.disabled = false;
  }
});

$('sta-form').addEventListener('submit', async (ev) => {
  ev.preventDefault();
  const btn = $('btn-save-sta');
  btn.disabled = true;
  try {
    const body = new URLSearchParams({
      ssid: $('sta-ssid').value,
      password: $('sta-pass').value
    });
    const res = await fetch('/api/wifi', {
      method: 'POST',
      headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
      body
    });
    const data = await res.json();
    showMsg('sta-msg', data.message || (data.ok ? 'Wi-Fi (STA) 設定已儲存至 NVS' : '儲存失敗'), !!data.ok);
    if (data.ok) {
      $('sta-pass').value = '';
      await loadStatus();
    }
    btn.disabled = false;
  } catch (e) {
    showMsg('sta-msg', '傳送失敗：' + e.message, false);
    btn.disabled = false;
  }
});

$('ap-form').addEventListener('submit', async (ev) => {
  ev.preventDefault();
  const btn = $('btn-save-ap');
  btn.disabled = true;
  try {
    const body = new URLSearchParams({
      ssid: $('ap-ssid').value,
      password: $('ap-pass').value
    });
    const res = await fetch('/api/ap', {
      method: 'POST',
      headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
      body
    });
    const data = await res.json();
    showMsg('ap-msg', data.message || (data.ok ? 'AP 設定已儲存至 NVS' : '儲存失敗'), !!data.ok);
    if (data.ok) {
      $('ap-pass').value = '';
      await loadStatus();
    }
    btn.disabled = false;
  } catch (e) {
    showMsg('ap-msg', '傳送失敗：' + e.message, false);
    btn.disabled = false;
  }
});

$('btn-reboot').addEventListener('click', async () => {
  if (!confirm('確定要重新啟動 ESP32-S3 以套用目前的 NVS 網路設定嗎？')) return;
  try {
    setAllButtonsDisabled(true);
    const res = await fetch('/api/reboot', { method: 'POST' });
    const data = await res.json();
    showMsg('reset-msg', data.message || 'ESP32-S3 正在重新啟動，請稍候...', !!data.ok);
    if (data.ok) {
      waitForReconnect('reset-msg');
    } else {
      setAllButtonsDisabled(false);
    }
  } catch (e) {
    showMsg('reset-msg', '傳送重啟指令失敗：' + e.message, false);
    setAllButtonsDisabled(false);
  }
});

$('btn-clear-sta').addEventListener('click', async () => {
  if (!confirm('確定要清除外部 Wi-Fi (STA) 設定嗎？（需重新啟動後才會切換至 AP 模式）')) return;
  const btn = $('btn-clear-sta');
  btn.disabled = true;
  try {
    const res = await fetch('/api/wifi/clear', { method: 'POST' });
    const data = await res.json();
    showMsg('reset-msg', data.message || '已清除 Wi-Fi (STA) 設定', !!data.ok);
    if (data.ok) {
      $('sta-ssid').value = '';
      $('sta-pass').value = '';
      await loadStatus();
    }
  } catch (e) {
    showMsg('reset-msg', '清除失敗：' + e.message, false);
  } finally {
    btn.disabled = false;
  }
});

$('btn-factory-reset').addEventListener('click', async () => {
  if (!confirm('確定要恢復出廠預設（清除 STA 與自訂 AP 熱點名稱/密碼）嗎？（需重新啟動後生效）')) return;
  const btn = $('btn-factory-reset');
  btn.disabled = true;
  try {
    const res = await fetch('/api/reset', { method: 'POST' });
    const data = await res.json();
    showMsg('reset-msg', data.message || '已恢復出廠預設', !!data.ok);
    if (data.ok) {
      $('sta-ssid').value = '';
      $('sta-pass').value = '';
      $('ap-ssid').value = '';
      $('ap-pass').value = '';
      await loadStatus();
    }
  } catch (e) {
    showMsg('reset-msg', '重置失敗：' + e.message, false);
  } finally {
    btn.disabled = false;
  }
});

loadStatus();
</script>
</body>
</html>
)rawliteral";

}  // namespace

ConfigPortal::ConfigPortal(uint16_t port, WifiManager& wifiManager, WifiConfigStore& store)
    : wifiManager_(wifiManager), store_(store), server_(port) {}

void ConfigPortal::begin() {
  if (wifiManager_.isApMode()) {
    dnsServer_.setErrorReplyCode(DNSReplyCode::NoError);
    dnsStarted_ = dnsServer_.start(kDnsPort, "*", wifiManager_.ip());
    if (dnsStarted_) {
      Serial.println("[Portal] Captive Portal DNS started on port 53.");
    }
  }

  server_.on("/", HTTP_GET, [this]() { handleRoot(); });
  server_.on("/api/status", HTTP_GET, [this]() { handleStatus(); });
  server_.on("/api/scan", HTTP_GET, [this]() { handleScan(); });
  server_.on("/api/wifi", HTTP_POST, [this]() { handleSaveWifi(); });
  server_.on("/api/ap", HTTP_POST, [this]() { handleSaveAp(); });
  server_.on("/api/mode", HTTP_POST, [this]() { handleSaveMode(); });
  server_.on("/api/wifi/clear", HTTP_POST, [this]() { handleClearWifi(); });
  server_.on("/api/reset", HTTP_POST, [this]() { handleFactoryReset(); });
  server_.on("/api/reboot", HTTP_POST, [this]() { handleReboot(); });
  server_.onNotFound([this]() { handleNotFound(); });

  server_.begin();
  Serial.println("[Portal] HTTP config server started.");
}

void ConfigPortal::loop() {
  if (restartPending_ && static_cast<long>(millis() - restartAtMs_) >= 0) {
    Serial.println("[Portal] Restarting ESP32-S3...");
    ESP.restart();
  }

  if (dnsStarted_) {
    dnsServer_.processNextRequest();
  }
  server_.handleClient();
}

void ConfigPortal::handleRoot() {
  server_.sendHeader("Cache-Control", "no-store");
  server_.send_P(200, "text/html; charset=utf-8", kIndexHtml);
}

void ConfigPortal::handleStatus() {
  WifiCredentials staCreds;
  const bool hasSta = store_.loadSta(staCreds);
  const bool staHasPass = hasSta && !staCreds.password.isEmpty();

  WifiCredentials apCreds;
  const bool hasCustomAp = store_.loadAp(apCreds);
  const bool apCustomPass = hasCustomAp && (apCreds.password != WIFI_AP_PASS);
  const String apSsid = hasCustomAp ? apCreds.ssid : String(WIFI_AP_SSID);

  const WifiBootMode bootMode = store_.loadMode();

  String json = "{";
  json += "\"mode\":\"";
  json += wifiManager_.isApMode() ? "AP" : "STA";
  json += "\",\"bootMode\":\"";
  json += (bootMode == WifiBootMode::kAp) ? "ap" : "sta";
  json += "\",\"ip\":\"";
  json += escapeJson(wifiManager_.ip().toString());
  json += "\",\"hostname\":\"";
  json += escapeJson(MDNS_HOSTNAME);
  json += "\",\"wsPort\":";
  json += String(WS_SERVER_PORT);
  json += ",\"staSsid\":\"";
  json += escapeJson(wifiManager_.staSsid());
  json += "\",\"savedStaSsid\":\"";
  json += escapeJson(hasSta ? staCreds.ssid : String(""));
  json += "\",\"staHasPass\":";
  json += staHasPass ? "true" : "false";
  json += ",\"rssi\":";
  json += String(wifiManager_.rssi());
  json += ",\"apSsid\":\"";
  json += escapeJson(apSsid);
  json += "\",\"customAp\":";
  json += hasCustomAp ? "true" : "false";
  json += ",\"apCustomPass\":";
  json += apCustomPass ? "true" : "false";
  json += "}";

  server_.sendHeader("Cache-Control", "no-store");
  server_.send(200, "application/json; charset=utf-8", json);
}

void ConfigPortal::handleScan() {
  const int count = WiFi.scanNetworks(false, false);
  std::vector<ScannedNetwork> networks;

  if (count > 0) {
    networks.reserve(count);
    for (int i = 0; i < count; ++i) {
      const String ssid = WiFi.SSID(i);
      if (ssid.isEmpty()) {
        continue;
      }
      const int32_t rssi = WiFi.RSSI(i);
      const bool secure = (WiFi.encryptionType(i) != WIFI_AUTH_OPEN);

      // 同一 SSID 可能有多台 AP，保留訊號最強的一筆。
      auto it = std::find_if(networks.begin(), networks.end(),
                             [&ssid](const ScannedNetwork& n) { return n.ssid == ssid; });
      if (it != networks.end()) {
        if (rssi > it->rssi) {
          it->rssi = rssi;
          it->secure = secure;
        }
      } else {
        networks.push_back({ssid, rssi, secure});
      }
    }
    std::sort(networks.begin(), networks.end(),
              [](const ScannedNetwork& a, const ScannedNetwork& b) { return a.rssi > b.rssi; });
  }
  WiFi.scanDelete();

  String json = "{\"networks\":[";
  for (size_t i = 0; i < networks.size(); ++i) {
    if (i > 0) {
      json += ',';
    }
    json += "{\"ssid\":\"";
    json += escapeJson(networks[i].ssid);
    json += "\",\"rssi\":";
    json += String(networks[i].rssi);
    json += ",\"secure\":";
    json += networks[i].secure ? "true" : "false";
    json += '}';
  }
  json += "]}";

  server_.sendHeader("Cache-Control", "no-store");
  server_.send(200, "application/json; charset=utf-8", json);
}

void ConfigPortal::handleSaveWifi() {
  const String ssid = server_.arg("ssid");
  const String password = server_.arg("password");

  if (ssid.isEmpty() || ssid.length() > WifiConfigStore::kMaxSsidLen) {
    server_.send(400, "application/json; charset=utf-8",
                 "{\"ok\":false,\"message\":\"SSID 不可為空且長度不可超過 32 bytes\"}");
    return;
  }
  if (password.length() > WifiConfigStore::kMaxPassLen) {
    server_.send(400, "application/json; charset=utf-8",
                 "{\"ok\":false,\"message\":\"密碼長度不可超過 63 bytes\"}");
    return;
  }

  if (!store_.saveSta(ssid, password)) {
    server_.send(500, "application/json; charset=utf-8",
                 "{\"ok\":false,\"message\":\"寫入 NVS 失敗\"}");
    return;
  }

  Serial.printf("[Portal] Saved STA credentials to NVS (SSID: \"%s\")\n", ssid.c_str());
  server_.send(200, "application/json; charset=utf-8",
               "{\"ok\":true,\"message\":\"Wi-Fi (STA) 設定已儲存至 NVS，請點擊下方「重新啟動 ESP32-S3」套用。\"}");
}

void ConfigPortal::handleSaveAp() {
  const String ssid = server_.arg("ssid");
  String password = server_.arg("password");

  if (ssid.isEmpty() || ssid.length() > WifiConfigStore::kMaxSsidLen) {
    server_.send(400, "application/json; charset=utf-8",
                 "{\"ok\":false,\"message\":\"AP 名稱不可為空且長度不可超過 32 bytes\"}");
    return;
  }

  // 若密碼留空，沿用目前既有的 AP 密碼（NVS 自訂密碼或出廠預設密碼），確保 AP 永遠有密碼。
  if (password.isEmpty()) {
    WifiCredentials existingAp;
    if (store_.loadAp(existingAp) &&
        existingAp.password.length() >= WifiConfigStore::kMinApPassLen) {
      password = existingAp.password;
    } else {
      password = WIFI_AP_PASS;
    }
  }

  if (password.length() < WifiConfigStore::kMinApPassLen ||
      password.length() > WifiConfigStore::kMaxPassLen) {
    server_.send(400, "application/json; charset=utf-8",
                 "{\"ok\":false,\"message\":\"AP 密碼不可留空，長度須為 8 至 63 bytes\"}");
    return;
  }

  if (!store_.saveAp(ssid, password)) {
    server_.send(500, "application/json; charset=utf-8",
                 "{\"ok\":false,\"message\":\"寫入 AP 設定至 NVS 失敗\"}");
    return;
  }

  Serial.printf("[Portal] Saved custom AP config to NVS (SSID: \"%s\")\n", ssid.c_str());
  server_.send(200, "application/json; charset=utf-8",
               "{\"ok\":true,\"message\":\"AP 熱點設定已儲存至 NVS，重新啟動後即可套用。\"}");
}

void ConfigPortal::handleSaveMode() {
  const String modeArg = server_.arg("mode");
  WifiBootMode mode;
  if (modeArg == "ap") {
    mode = WifiBootMode::kAp;
  } else if (modeArg == "sta") {
    mode = WifiBootMode::kSta;
  } else {
    server_.send(400, "application/json; charset=utf-8",
                 "{\"ok\":false,\"message\":\"無效的啟動模式，請選擇 sta 或 ap\"}");
    return;
  }

  if (!store_.saveMode(mode)) {
    server_.send(500, "application/json; charset=utf-8",
                 "{\"ok\":false,\"message\":\"寫入啟動模式至 NVS 失敗\"}");
    return;
  }

  Serial.printf("[Portal] Saved boot mode to NVS: %s\n", modeArg.c_str());
  server_.send(200, "application/json; charset=utf-8",
               "{\"ok\":true,\"message\":\"啟動模式已儲存至 NVS，請點擊下方「重新啟動 ESP32-S3」套用。\"}");
}

void ConfigPortal::handleClearWifi() {
  if (!store_.clearSta()) {
    server_.send(500, "application/json; charset=utf-8",
                 "{\"ok\":false,\"message\":\"清除 STA 設定失敗\"}");
    return;
  }

  Serial.println("[Portal] Cleared NVS STA credentials (reboot required to take effect).");
  server_.send(200, "application/json; charset=utf-8",
               "{\"ok\":true,\"message\":\"已清除 Wi-Fi (STA) 設定，點擊「重新啟動 ESP32-S3」後將進入 AP 模式。\"}");
}

void ConfigPortal::handleFactoryReset() {
  if (!store_.clearAll()) {
    server_.send(500, "application/json; charset=utf-8",
                 "{\"ok\":false,\"message\":\"恢復出廠預設失敗\"}");
    return;
  }

  Serial.println("[Portal] Factory reset NVS Wi-Fi & AP settings (reboot required).");
  server_.send(200, "application/json; charset=utf-8",
               "{\"ok\":true,\"message\":\"已恢復出廠預設（STA 與自訂 AP 已清除），請點擊「重新啟動 ESP32-S3」生效。\"}");
}

void ConfigPortal::handleReboot() {
  Serial.println("[Portal] Reboot requested via web portal.");
  server_.send(200, "application/json; charset=utf-8",
               "{\"ok\":true,\"message\":\"ESP32-S3 正在重新啟動並套用新設定，請稍候...\"}");
  scheduleRestart();
}

void ConfigPortal::handleNotFound() {
  if (wifiManager_.isApMode()) {
    server_.sendHeader("Cache-Control", "no-store");
    server_.sendHeader("Location", String("http://") + wifiManager_.ip().toString() + "/", true);
    server_.send(302, "text/plain", "");
    return;
  }

  server_.send(404, "text/plain; charset=utf-8", "Not Found");
}

void ConfigPortal::scheduleRestart() {
  restartPending_ = true;
  restartAtMs_ = millis() + kRestartDelayMs;
}

String ConfigPortal::escapeJson(const String& input) {
  String out;
  out.reserve(input.length() + 8);
  for (size_t i = 0; i < input.length(); ++i) {
    const char c = input.charAt(i);
    switch (c) {
      case '\"':
        out += "\\\"";
        break;
      case '\\':
        out += "\\\\";
        break;
      case '\b':
        out += "\\b";
        break;
      case '\f':
        out += "\\f";
        break;
      case '\n':
        out += "\\n";
        break;
      case '\r':
        out += "\\r";
        break;
      case '\t':
        out += "\\t";
        break;
      default:
        if (static_cast<unsigned char>(c) < 0x20) {
          char buf[7];
          snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned char>(c));
          out += buf;
        } else {
          out += c;
        }
        break;
    }
  }
  return out;
}

}  // namespace kvm
