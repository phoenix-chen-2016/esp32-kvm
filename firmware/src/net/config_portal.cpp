#include "config_portal.h"

#include <ESPmDNS.h>
#include <WiFi.h>
#include <esp_random.h>

#ifdef HTTP_ANY
#undef HTTP_ANY
#endif
#include <WebServer.h>

#include <algorithm>
#include <cstring>
#include <vector>

#include "auth_hmac.h"

#if __has_include("config.h")
#include "config.h"
#else
#include "config.example.h"
#endif

#ifndef HTTPS_SERVER_PORT
#define HTTPS_SERVER_PORT 443
#endif

namespace kvm {

namespace {

constexpr byte kDnsPort = 53;
constexpr unsigned long kRestartDelayMs = 800;
constexpr unsigned long kLoginNonceTtlMs = 60000;
constexpr unsigned long kSessionIdleTtlMs = 30UL * 60UL * 1000UL;
constexpr size_t kSessionTokenBytes = 16;
constexpr const char* kSessionCookieName = "kvm_sid";
constexpr size_t kMaxSmallPostBodyLen = 2048;
constexpr size_t kMaxTlsPostBodyLen = 24576;

ConfigPortal* gPortalInstance = nullptr;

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
  input[type=text], input[type=password], textarea {
    width: 100%; padding: 10px 12px; border-radius: 8px;
    border: 1px solid var(--border); background: var(--bg); color: var(--text);
    font-size: 0.95rem;
  }
  textarea {
    font-family: ui-monospace, monospace; font-size: 0.78rem;
    min-height: 92px; resize: vertical;
  }
  input[type=file] {
    width: 100%; font-size: 0.84rem; color: var(--muted); margin-bottom: 6px;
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
  <div class="row-between">
    <div>
      <h1>ESP32-S3 KVM 網路設定</h1>
      <p class="sub">所有 Wi-Fi、AP、密碼與 TLS 憑證皆儲存於裝置 NVS，不寫入程式碼。</p>
    </div>
    <button type="button" id="btn-logout" style="display:none">登出</button>
  </div>

  <div class="card" id="login-card" style="display:none">
    <h2>請輸入密碼</h2>
    <form id="login-form">
      <label for="login-pass">連線與管理密碼</label>
      <div class="pw-row">
        <input id="login-pass" type="password" maxlength="63" required autocomplete="current-password" placeholder="輸入密碼">
        <button type="button" data-toggle="login-pass">顯示</button>
      </div>
      <button type="submit" class="btn-primary" id="btn-login">登入設定頁面</button>
    </form>
    <p class="hint">此密碼與鍵鼠 WebSocket 連線共用，登入時採用 HMAC-SHA256 Challenge-Response 驗證（不傳送明文密碼）。若忘記密碼，可長按開發板 <b>BOOT</b> 鍵 3 秒恢復出廠預設。</p>
    <div class="msg" id="login-msg"></div>
  </div>

  <div id="portal-content" style="display:none;flex-direction:column;gap:16px">
  <div class="card">
    <h2>目前狀態</h2>
    <div class="grid">
      <div class="k">目前運行</div><div class="v" id="st-mode">讀取中...</div>
      <div class="k">開機模式</div><div class="v" id="st-boot-mode">-</div>
      <div class="k">IP 位址</div><div class="v" id="st-ip">-</div>
      <div class="k">WebSocket</div><div class="v" id="st-ws">-</div>
      <div class="k">安全與 TLS</div><div class="v" id="st-sec">-</div>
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
    <h2>安全驗證與 TLS 憑證</h2>
    <form id="auth-form">
      <label for="auth-pass">管理與鍵鼠連線密碼（4–63 字元）<span id="auth-pass-badge"></span></label>
      <div class="pw-row">
        <input id="auth-pass" name="password" type="password" minlength="4" maxlength="63" required autocomplete="new-password" placeholder="輸入新的連線密碼">
        <button type="button" data-toggle="auth-pass">顯示</button>
      </div>
      <button type="submit" class="btn-primary" id="btn-save-auth">更新連線密碼</button>
    </form>
    <p class="hint">此密碼同時保護 WebSocket 鍵鼠控制與本設定頁面（均採用 HMAC-SHA256 Challenge-Response，免帳號）。更新後立即生效。</p>
    <div class="msg" id="auth-msg"></div>

    <hr style="border:none;border-top:1px solid var(--border);margin:16px 0">

    <form id="tls-form">
      <label for="tls-cert">TLS 憑證（PEM，.crt / .pem）<span id="tls-badge"></span></label>
      <input id="tls-cert-file" type="file" accept=".pem,.crt,.cer,.txt">
      <textarea id="tls-cert" name="cert" placeholder="-----BEGIN CERTIFICATE-----&#10;...&#10;-----END CERTIFICATE-----"></textarea>

      <label for="tls-key">TLS 私鑰（PEM，無密碼保護，.key / .pem）</label>
      <input id="tls-key-file" type="file" accept=".pem,.key,.txt">
      <textarea id="tls-key" name="key" placeholder="-----BEGIN PRIVATE KEY-----&#10;...&#10;-----END PRIVATE KEY-----"></textarea>

      <button type="submit" class="btn-primary" id="btn-save-tls">上傳並儲存 TLS 憑證</button>
      <button type="button" class="btn-warn" style="margin-top:10px" id="btn-clear-tls">清除憑證並關閉 TLS</button>
    </form>
    <p class="hint">上傳有效憑證與私鑰並重新啟動後，設定頁面與 WebSocket 將統一升級為 <b>https://</b> 與 <b>wss://&lt;裝置位址&gt;/ws</b>（共用 Port 443，Port 80 自動導向）。</p>
    <div class="msg" id="tls-msg"></div>
  </div>

  <div class="card">
    <h2>套用與重置</h2>
    <button type="button" class="btn-primary" style="margin-top:0" id="btn-reboot">重新啟動 ESP32-S3（套用新設定）</button>
    <button type="button" class="btn-warn" style="margin-top:10px" id="btn-clear-sta">清除 Wi-Fi (STA) 設定</button>
    <button type="button" class="btn-danger" id="btn-factory-reset">恢復出廠預設（清除 Wi-Fi、AP、密碼與 TLS）</button>
    <p class="hint">所有儲存與清除動作會先寫入 NVS，點擊「重新啟動」後才會切換網路與 TLS 設定生效。若忘記密碼，亦可長按開發板上的 <b>BOOT</b> 鍵 3 秒恢復出廠預設。</p>
    <div class="msg" id="reset-msg"></div>
  </div>
  </div>
</div>

<script>
const $ = (id) => document.getElementById(id);

const SHA256_K = new Uint32Array([
  0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
  0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
  0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
  0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
  0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
  0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
  0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
  0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
]);
function rotr(x, n) { return (x >>> n) | (x << (32 - n)); }
function sha256(data) {
  const len = data.length, bitLen = len * 8;
  const total = Math.ceil((len + 9) / 64) * 64;
  const pad = new Uint8Array(total);
  pad.set(data); pad[len] = 0x80;
  const dv = new DataView(pad.buffer);
  dv.setUint32(total - 8, Math.floor(bitLen / 0x100000000), false);
  dv.setUint32(total - 4, bitLen >>> 0, false);
  let h0=0x6a09e667,h1=0xbb67ae85,h2=0x3c6ef372,h3=0xa54ff53a,h4=0x510e527f,h5=0x9b05688c,h6=0x1f83d9ab,h7=0x5be0cd19;
  const w = new Uint32Array(64);
  for (let off = 0; off < total; off += 64) {
    for (let i = 0; i < 16; i++) w[i] = dv.getUint32(off + i * 4, false);
    for (let i = 16; i < 64; i++) {
      const s0 = rotr(w[i-15],7)^rotr(w[i-15],18)^(w[i-15]>>>3);
      const s1 = rotr(w[i-2],17)^rotr(w[i-2],19)^(w[i-2]>>>10);
      w[i] = (w[i-16] + s0 + w[i-7] + s1) >>> 0;
    }
    let a=h0,b=h1,c=h2,d=h3,e=h4,f=h5,g=h6,h=h7;
    for (let i = 0; i < 64; i++) {
      const s1 = rotr(e,6)^rotr(e,11)^rotr(e,25);
      const ch = (e & f) ^ (~e & g);
      const t1 = (h + s1 + ch + SHA256_K[i] + w[i]) >>> 0;
      const s0 = rotr(a,2)^rotr(a,13)^rotr(a,22);
      const maj = (a & b) ^ (a & c) ^ (b & c);
      const t2 = (s0 + maj) >>> 0;
      h=g; g=f; f=e; e=(d+t1)>>>0; d=c; c=b; b=a; a=(t1+t2)>>>0;
    }
    h0=(h0+a)>>>0; h1=(h1+b)>>>0; h2=(h2+c)>>>0; h3=(h3+d)>>>0;
    h4=(h4+e)>>>0; h5=(h5+f)>>>0; h6=(h6+g)>>>0; h7=(h7+h)>>>0;
  }
  const out = new Uint8Array(32), ov = new DataView(out.buffer);
  [h0,h1,h2,h3,h4,h5,h6,h7].forEach((v,i) => ov.setUint32(i*4, v, false));
  return out;
}
function hmacSha256Hex(password, nonceHex) {
  const keyBytes = new TextEncoder().encode(password);
  const msg = new Uint8Array(nonceHex.length / 2);
  for (let i = 0; i < msg.length; i++) msg[i] = parseInt(nonceHex.substr(i * 2, 2), 16);
  const kb = new Uint8Array(64);
  kb.set(keyBytes.length > 64 ? sha256(keyBytes) : keyBytes);
  const ip = new Uint8Array(64 + msg.length), op = new Uint8Array(96);
  for (let i = 0; i < 64; i++) { ip[i] = kb[i] ^ 0x36; op[i] = kb[i] ^ 0x5c; }
  ip.set(msg, 64); op.set(sha256(ip), 64);
  return Array.from(sha256(op)).map((b) => b.toString(16).padStart(2, '0')).join('');
}

function showLogin(msgText) {
  $('portal-content').style.display = 'none';
  $('btn-logout').style.display = 'none';
  $('login-card').style.display = 'block';
  if (msgText) {
    showMsg('login-msg', msgText, false);
  }
  $('login-pass').focus();
}

function showPortal() {
  $('login-card').style.display = 'none';
  $('portal-content').style.display = 'flex';
  $('btn-logout').style.display = 'inline-block';
}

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
      if (res.status === 401) {
        clearInterval(timer);
        setAllButtonsDisabled(false);
        showLogin('ESP32-S3 已重新啟動，請重新輸入密碼登入。');
        return;
      }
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
    if (res.status === 401) {
      showLogin();
      return;
    }
    const d = await res.json();
    showPortal();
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
    const wsScheme = d.tlsActive ? 'wss://' : 'ws://';
    const wsPath = d.wsPath || '/ws';
    $('st-ws').textContent = wsScheme + d.ip + wsPath + '  (' + wsScheme + d.hostname + '.local' + wsPath + ')';

    const secEl = $('st-sec');
    secEl.textContent = '';
    const authBadge = document.createElement('span');
    authBadge.className = 'badge ' + (d.authCustomPass ? 'badge-sta' : 'badge-ap');
    authBadge.textContent = d.authCustomPass ? '已自訂連線密碼' : '預設連線密碼';
    secEl.appendChild(authBadge);
    const tlsStatusBadge = document.createElement('span');
    tlsStatusBadge.className = 'badge inline-badge ' + (d.tlsActive ? 'badge-sta' : (d.tlsConfigured ? 'badge-ap' : 'badge-muted'));
    tlsStatusBadge.textContent = d.tlsActive ? 'TLS 運作中 (wss)' : (d.tlsConfigured ? '已存憑證（待重啟）' : '未啟用 TLS');
    secEl.appendChild(tlsStatusBadge);

    if (d.authCustomPass) {
      setBadge($('auth-pass-badge'), '已自訂密碼', 'badge-sta');
    } else {
      setBadge($('auth-pass-badge'), '出廠預設密碼', 'badge-ap');
    }

    if (d.tlsActive) {
      setBadge($('tls-badge'), 'TLS 運作中', 'badge-sta');
    } else if (d.tlsConfigured) {
      setBadge($('tls-badge'), '已儲存（重啟後生效）', 'badge-ap');
    } else {
      setBadge($('tls-badge'), '未啟用', 'badge-muted');
    }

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

function bindPemFileInput(fileInputId, textareaId) {
  $(fileInputId).addEventListener('change', async (ev) => {
    const file = ev.target.files && ev.target.files[0];
    if (!file) return;
    try {
      $(textareaId).value = await file.text();
    } catch (e) {
      showMsg('tls-msg', '讀取檔案失敗：' + e.message, false);
    }
  });
}
bindPemFileInput('tls-cert-file', 'tls-cert');
bindPemFileInput('tls-key-file', 'tls-key');

$('auth-form').addEventListener('submit', async (ev) => {
  ev.preventDefault();
  const btn = $('btn-save-auth');
  btn.disabled = true;
  try {
    const body = new URLSearchParams({ password: $('auth-pass').value });
    const res = await fetch('/api/auth', {
      method: 'POST',
      headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
      body
    });
    const data = await res.json();
    showMsg('auth-msg', data.message || (data.ok ? '密碼已更新' : '更新失敗'), !!data.ok);
    if (data.ok) {
      $('auth-pass').value = '';
    }
  } catch (e) {
    showMsg('auth-msg', '傳送失敗：' + e.message, false);
  } finally {
    btn.disabled = false;
  }
});

$('tls-form').addEventListener('submit', async (ev) => {
  ev.preventDefault();
  const btn = $('btn-save-tls');
  btn.disabled = true;
  try {
    const body = new URLSearchParams({
      cert: $('tls-cert').value,
      key: $('tls-key').value
    });
    const res = await fetch('/api/tls', {
      method: 'POST',
      headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
      body
    });
    const data = await res.json();
    showMsg('tls-msg', data.message || (data.ok ? 'TLS 憑證已儲存' : '儲存失敗'), !!data.ok);
    if (data.ok) {
      $('tls-cert').value = '';
      $('tls-key').value = '';
      $('tls-cert-file').value = '';
      $('tls-key-file').value = '';
      await loadStatus();
    }
  } catch (e) {
    showMsg('tls-msg', '上傳失敗：' + e.message, false);
  } finally {
    btn.disabled = false;
  }
});

$('btn-clear-tls').addEventListener('click', async () => {
  if (!confirm('確定要清除 TLS 憑證並切回一般 ws:// 嗎？（需重新啟動後生效）')) return;
  const btn = $('btn-clear-tls');
  btn.disabled = true;
  try {
    const res = await fetch('/api/tls/clear', { method: 'POST' });
    const data = await res.json();
    showMsg('tls-msg', data.message || '已清除 TLS 憑證', !!data.ok);
    if (data.ok) {
      await loadStatus();
    }
  } catch (e) {
    showMsg('tls-msg', '清除失敗：' + e.message, false);
  } finally {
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

$('login-form').addEventListener('submit', async (ev) => {
  ev.preventDefault();
  const btn = $('btn-login');
  btn.disabled = true;
  try {
    const chRes = await fetch('/api/auth/challenge', { cache: 'no-store' });
    const ch = await chRes.json();
    const response = hmacSha256Hex($('login-pass').value, ch.nonce);
    const body = new URLSearchParams({ response });
    const res = await fetch('/api/auth/login', {
      method: 'POST',
      headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
      body
    });
    const data = await res.json();
    if (res.ok && data.ok) {
      $('login-pass').value = '';
      $('login-msg').style.display = 'none';
      await loadStatus();
    } else {
      showMsg('login-msg', data.message || '密碼錯誤', false);
      $('login-pass').select();
    }
  } catch (e) {
    showMsg('login-msg', '登入失敗：' + e.message, false);
  } finally {
    btn.disabled = false;
  }
});

$('btn-logout').addEventListener('click', async () => {
  try {
    await fetch('/api/auth/logout', { method: 'POST' });
  } catch (_) {}
  showLogin('已登出');
});

loadStatus();
</script>
</body>
</html>
)rawliteral";

}  // namespace

ConfigPortal::ConfigPortal(uint16_t httpPort, WifiManager& wifiManager, WifiConfigStore& store,
                           SecurityConfigStore& securityStore)
    : httpPort_(httpPort),
      wifiManager_(wifiManager),
      store_(store),
      securityStore_(securityStore) {}

ConfigPortal::~ConfigPortal() {
  if (portalServer_ != nullptr) {
    httpd_ssl_stop(portalServer_);
    portalServer_ = nullptr;
  }
}

void ConfigPortal::begin() {
  gPortalInstance = this;

  if (wifiManager_.isApMode()) {
    dnsServer_.setErrorReplyCode(DNSReplyCode::NoError);
    dnsStarted_ = dnsServer_.start(kDnsPort, "*", wifiManager_.ip());
    if (dnsStarted_) {
      Serial.println("[Portal] Captive Portal DNS started on port 53.");
    }
  }

  const bool hasTls = securityStore_.loadTlsCredentials(tlsCert_, tlsKey_);
  if (hasTls) {
    if (startPortalServer(true)) {
      httpsActive_ = true;
      MDNS.addService("https", "tcp", HTTPS_SERVER_PORT);
      startHttpRedirectServer();
      Serial.printf("[Portal] HTTPS config server started on port %u (HTTP port %u redirects to HTTPS).\n",
                    static_cast<unsigned>(HTTPS_SERVER_PORT), static_cast<unsigned>(httpPort_));
      return;
    }
    Serial.println("[Portal] Failed to start HTTPS portal; falling back to plain HTTP.");
    tlsCert_ = "";
    tlsKey_ = "";
  }

  if (startPortalServer(false)) {
    httpsActive_ = false;
    Serial.printf("[Portal] HTTP config server started on port %u (password-only auth).\n",
                  static_cast<unsigned>(httpPort_));
  } else {
    Serial.printf("[Portal] ERROR: Failed to start config portal on port %u!\n",
                  static_cast<unsigned>(httpPort_));
  }
}

bool ConfigPortal::startPortalServer(bool useTls) {
  httpd_ssl_config_t config = HTTPD_SSL_CONFIG_DEFAULT();
  // 每條 TLS 連線約佔 35~40 KB RAM；限制 TLS 同時連線數為 3 並啟用 LRU 清理，避免 OOM 導致首次連線失敗
  config.httpd.max_open_sockets = useTls ? 3 : 6;
  config.httpd.max_uri_handlers = 20;
  config.httpd.lru_purge_enable = true;
  config.httpd.stack_size = useTls ? 8192 : 6144;
  config.httpd.ctrl_port = 32770;

  if (useTls) {
    config.transport_mode = HTTPD_SSL_TRANSPORT_SECURE;
    config.port_secure = HTTPS_SERVER_PORT;
    config.servercert = reinterpret_cast<const uint8_t*>(tlsCert_.c_str());
    config.servercert_len = tlsCert_.length() + 1;
    config.prvtkey_pem = reinterpret_cast<const uint8_t*>(tlsKey_.c_str());
    config.prvtkey_len = tlsKey_.length() + 1;
  } else {
    config.transport_mode = HTTPD_SSL_TRANSPORT_INSECURE;
    config.port_insecure = httpPort_;
  }

  const esp_err_t err = httpd_ssl_start(&portalServer_, &config);
  if (err != ESP_OK) {
    Serial.printf("[Portal] httpd_ssl_start(%s) failed: %d\n", useTls ? "HTTPS" : "HTTP", err);
    portalServer_ = nullptr;
    return false;
  }

  auto registerRoute = [this](const char* uri, httpd_method_t method,
                              esp_err_t (*handler)(httpd_req_t*)) {
    httpd_uri_t def{};
    def.uri = uri;
    def.method = method;
    def.handler = handler;
    def.user_ctx = this;
    httpd_register_uri_handler(portalServer_, &def);
  };

  registerRoute("/", HTTP_GET, &ConfigPortal::routeRoot);
  registerRoute("/api/auth/challenge", HTTP_GET, &ConfigPortal::routeAuthChallenge);
  registerRoute("/api/auth/login", HTTP_POST, &ConfigPortal::routeAuthLogin);
  registerRoute("/api/auth/logout", HTTP_POST, &ConfigPortal::routeAuthLogout);
  registerRoute("/api/status", HTTP_GET, &ConfigPortal::routeStatus);
  registerRoute("/api/scan", HTTP_GET, &ConfigPortal::routeScan);
  registerRoute("/api/wifi", HTTP_POST, &ConfigPortal::routeSaveWifi);
  registerRoute("/api/ap", HTTP_POST, &ConfigPortal::routeSaveAp);
  registerRoute("/api/mode", HTTP_POST, &ConfigPortal::routeSaveMode);
  registerRoute("/api/auth", HTTP_POST, &ConfigPortal::routeSaveAuth);
  registerRoute("/api/tls", HTTP_POST, &ConfigPortal::routeSaveTls);
  registerRoute("/api/tls/clear", HTTP_POST, &ConfigPortal::routeClearTls);
  registerRoute("/api/wifi/clear", HTTP_POST, &ConfigPortal::routeClearWifi);
  registerRoute("/api/reset", HTTP_POST, &ConfigPortal::routeFactoryReset);
  registerRoute("/api/reboot", HTTP_POST, &ConfigPortal::routeReboot);
  httpd_register_err_handler(portalServer_, HTTPD_404_NOT_FOUND, &ConfigPortal::routeNotFound);

  return true;
}

void ConfigPortal::startHttpRedirectServer() {
  redirectServer_.reset(new WebServer(httpPort_));
  redirectServer_->onNotFound([this]() {
    String host = wifiManager_.isApMode() ? wifiManager_.ip().toString() : redirectServer_->hostHeader();
    if (host.isEmpty()) {
      host = String(MDNS_HOSTNAME) + ".local";
    }
    const int colonIdx = host.indexOf(':');
    if (colonIdx > 0) {
      host = host.substring(0, colonIdx);
    }
    redirectServer_->sendHeader("Cache-Control", "no-store");
    redirectServer_->sendHeader("Location", "https://" + host + "/", true);
    redirectServer_->send(302, "text/plain", "");
  });
  redirectServer_->begin();
}

void ConfigPortal::loop() {
  if (restartPending_.load() && static_cast<long>(millis() - restartAtMs_.load()) >= 0) {
    Serial.println("[Portal] Restarting ESP32-S3...");
    ESP.restart();
  }

  if (dnsStarted_) {
    dnsServer_.processNextRequest();
  }
  if (redirectServer_) {
    redirectServer_->handleClient();
  }
}

esp_err_t ConfigPortal::routeRoot(httpd_req_t* req) {
  return static_cast<ConfigPortal*>(req->user_ctx)->handleRoot(req);
}
esp_err_t ConfigPortal::routeAuthChallenge(httpd_req_t* req) {
  return static_cast<ConfigPortal*>(req->user_ctx)->handleAuthChallenge(req);
}
esp_err_t ConfigPortal::routeAuthLogin(httpd_req_t* req) {
  return static_cast<ConfigPortal*>(req->user_ctx)->handleAuthLogin(req);
}
esp_err_t ConfigPortal::routeAuthLogout(httpd_req_t* req) {
  return static_cast<ConfigPortal*>(req->user_ctx)->handleAuthLogout(req);
}
esp_err_t ConfigPortal::routeStatus(httpd_req_t* req) {
  return static_cast<ConfigPortal*>(req->user_ctx)->handleStatus(req);
}
esp_err_t ConfigPortal::routeScan(httpd_req_t* req) {
  return static_cast<ConfigPortal*>(req->user_ctx)->handleScan(req);
}
esp_err_t ConfigPortal::routeSaveWifi(httpd_req_t* req) {
  return static_cast<ConfigPortal*>(req->user_ctx)->handleSaveWifi(req);
}
esp_err_t ConfigPortal::routeSaveAp(httpd_req_t* req) {
  return static_cast<ConfigPortal*>(req->user_ctx)->handleSaveAp(req);
}
esp_err_t ConfigPortal::routeSaveMode(httpd_req_t* req) {
  return static_cast<ConfigPortal*>(req->user_ctx)->handleSaveMode(req);
}
esp_err_t ConfigPortal::routeSaveAuth(httpd_req_t* req) {
  return static_cast<ConfigPortal*>(req->user_ctx)->handleSaveAuth(req);
}
esp_err_t ConfigPortal::routeSaveTls(httpd_req_t* req) {
  return static_cast<ConfigPortal*>(req->user_ctx)->handleSaveTls(req);
}
esp_err_t ConfigPortal::routeClearTls(httpd_req_t* req) {
  return static_cast<ConfigPortal*>(req->user_ctx)->handleClearTls(req);
}
esp_err_t ConfigPortal::routeClearWifi(httpd_req_t* req) {
  return static_cast<ConfigPortal*>(req->user_ctx)->handleClearWifi(req);
}
esp_err_t ConfigPortal::routeFactoryReset(httpd_req_t* req) {
  return static_cast<ConfigPortal*>(req->user_ctx)->handleFactoryReset(req);
}
esp_err_t ConfigPortal::routeReboot(httpd_req_t* req) {
  return static_cast<ConfigPortal*>(req->user_ctx)->handleReboot(req);
}
esp_err_t ConfigPortal::routeNotFound(httpd_req_t* req, httpd_err_code_t /*err*/) {
  if (gPortalInstance != nullptr) {
    return gPortalInstance->handleNotFound(req);
  }
  httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "Not Found");
  return ESP_OK;
}

esp_err_t ConfigPortal::sendJson(httpd_req_t* req, const char* status, const String& json) {
  httpd_resp_set_status(req, status);
  httpd_resp_set_type(req, "application/json; charset=utf-8");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  httpd_resp_set_hdr(req, "Connection", "close");
  return httpd_resp_send(req, json.c_str(), json.length());
}

bool ConfigPortal::readPostBody(httpd_req_t* req, String& out, size_t maxLen) {
  const size_t totalLen = req->content_len;
  if (totalLen > maxLen) {
    return false;
  }
  out = "";
  if (totalLen == 0) {
    return true;
  }
  std::unique_ptr<char[]> buf(new char[totalLen + 1]);
  if (!buf) {
    return false;
  }
  size_t received = 0;
  while (received < totalLen) {
    const int ret = httpd_req_recv(req, buf.get() + received, totalLen - received);
    if (ret <= 0) {
      if (ret == HTTPD_SOCK_ERR_TIMEOUT) {
        continue;
      }
      return false;
    }
    received += static_cast<size_t>(ret);
  }
  buf[totalLen] = '\0';
  out.concat(buf.get(), totalLen);
  return true;
}

bool ConfigPortal::requireAuth(httpd_req_t* req) {
  const unsigned long now = millis();
  if (!sessionToken_.isEmpty() && (now - sessionLastUsedMs_ >= kSessionIdleTtlMs)) {
    sessionToken_ = "";
  }

  if (!sessionToken_.isEmpty()) {
    const size_t hdrLen = httpd_req_get_hdr_value_len(req, "Cookie");
    if (hdrLen > 0 && hdrLen < 512) {
      std::unique_ptr<char[]> buf(new char[hdrLen + 1]);
      if (buf && httpd_req_get_hdr_value_str(req, "Cookie", buf.get(), hdrLen + 1) == ESP_OK) {
        const String sid = extractCookieValue(String(buf.get()), kSessionCookieName);
        if (sid.length() == sessionToken_.length() &&
            constantTimeEqual(reinterpret_cast<const uint8_t*>(sid.c_str()),
                              reinterpret_cast<const uint8_t*>(sessionToken_.c_str()),
                              sessionToken_.length())) {
          sessionLastUsedMs_ = now;
          return true;
        }
      }
    }
  }

  sendJson(req, "401 Unauthorized",
           "{\"ok\":false,\"authRequired\":true,\"message\":\"請先輸入密碼登入\"}");
  return false;
}

esp_err_t ConfigPortal::handleRoot(httpd_req_t* req) {
  httpd_resp_set_type(req, "text/html; charset=utf-8");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  httpd_resp_set_hdr(req, "Connection", "close");
  return httpd_resp_send(req, kIndexHtml, HTTPD_RESP_USE_STRLEN);
}

esp_err_t ConfigPortal::handleAuthChallenge(httpd_req_t* req) {
  esp_fill_random(loginNonce_, kAuthNonceSize);
  loginNonceValid_ = true;
  loginNonceAtMs_ = millis();

  String json = "{\"nonce\":\"";
  json += toHex(loginNonce_, kAuthNonceSize);
  json += "\"}";
  return sendJson(req, "200 OK", json);
}

esp_err_t ConfigPortal::handleAuthLogin(httpd_req_t* req) {
  const unsigned long now = millis();
  if (!loginNonceValid_ || (now - loginNonceAtMs_ > kLoginNonceTtlMs)) {
    loginNonceValid_ = false;
    return sendJson(req, "401 Unauthorized",
                    "{\"ok\":false,\"message\":\"驗證挑戰已過期，請再試一次\"}");
  }

  uint8_t nonceCopy[kAuthNonceSize];
  std::memcpy(nonceCopy, loginNonce_, kAuthNonceSize);
  loginNonceValid_ = false;

  String body;
  if (!readPostBody(req, body, kMaxSmallPostBodyLen)) {
    return sendJson(req, "400 Bad Request", "{\"ok\":false,\"message\":\"請求內容過大或無效\"}");
  }

  const String responseHex = getFormParam(body, "response");
  uint8_t responseBytes[kAuthDigestSize];
  if (!fromHex(responseHex, responseBytes, kAuthDigestSize)) {
    return sendJson(req, "400 Bad Request", "{\"ok\":false,\"message\":\"驗證格式錯誤\"}");
  }

  const String password = securityStore_.loadAuthPassword();
  uint8_t expected[kAuthDigestSize];
  hmacSha256(reinterpret_cast<const uint8_t*>(password.c_str()), password.length(), nonceCopy,
             kAuthNonceSize, expected);

  if (!constantTimeEqual(responseBytes, expected, kAuthDigestSize)) {
    Serial.println("[Portal] Login failed: invalid password.");
    return sendJson(req, "401 Unauthorized", "{\"ok\":false,\"message\":\"密碼錯誤\"}");
  }

  uint8_t sidBytes[kSessionTokenBytes];
  esp_fill_random(sidBytes, sizeof(sidBytes));
  sessionToken_ = toHex(sidBytes, sizeof(sidBytes));
  sessionLastUsedMs_ = now;

  String cookie = String(kSessionCookieName) + "=" + sessionToken_ +
                  "; Path=/; HttpOnly; SameSite=Strict";
  if (httpsActive_) {
    cookie += "; Secure";
  }

  Serial.println("[Portal] Login succeeded.");
  httpd_resp_set_hdr(req, "Set-Cookie", cookie.c_str());
  return sendJson(req, "200 OK", "{\"ok\":true}");
}

esp_err_t ConfigPortal::handleAuthLogout(httpd_req_t* req) {
  sessionToken_ = "";
  String cookie = String(kSessionCookieName) + "=; Path=/; Max-Age=0; HttpOnly; SameSite=Strict";
  if (httpsActive_) {
    cookie += "; Secure";
  }
  httpd_resp_set_hdr(req, "Set-Cookie", cookie.c_str());
  return sendJson(req, "200 OK", "{\"ok\":true}");
}

esp_err_t ConfigPortal::handleStatus(httpd_req_t* req) {
  if (!requireAuth(req)) {
    return ESP_OK;
  }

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
  json += "\",\"wsPath\":\"/ws\",\"staSsid\":\"";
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
  json += ",\"authCustomPass\":";
  json += securityStore_.hasCustomAuthPassword() ? "true" : "false";
  json += ",\"tlsConfigured\":";
  json += securityStore_.hasTlsCredentials() ? "true" : "false";
  json += ",\"tlsActive\":";
  json += httpsActive_ ? "true" : "false";
  json += ",\"httpsActive\":";
  json += httpsActive_ ? "true" : "false";
  json += "}";

  return sendJson(req, "200 OK", json);
}

esp_err_t ConfigPortal::handleScan(httpd_req_t* req) {
  if (!requireAuth(req)) {
    return ESP_OK;
  }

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

  return sendJson(req, "200 OK", json);
}

esp_err_t ConfigPortal::handleSaveWifi(httpd_req_t* req) {
  if (!requireAuth(req)) {
    return ESP_OK;
  }

  String body;
  if (!readPostBody(req, body, kMaxSmallPostBodyLen)) {
    return sendJson(req, "400 Bad Request", "{\"ok\":false,\"message\":\"請求內容無效\"}");
  }
  const String ssid = getFormParam(body, "ssid");
  const String password = getFormParam(body, "password");

  if (ssid.isEmpty() || ssid.length() > WifiConfigStore::kMaxSsidLen) {
    return sendJson(req, "400 Bad Request",
                    "{\"ok\":false,\"message\":\"SSID 不可為空且長度不可超過 32 bytes\"}");
  }
  if (password.length() > WifiConfigStore::kMaxPassLen) {
    return sendJson(req, "400 Bad Request",
                    "{\"ok\":false,\"message\":\"密碼長度不可超過 63 bytes\"}");
  }

  if (!store_.saveSta(ssid, password)) {
    return sendJson(req, "500 Internal Server Error",
                    "{\"ok\":false,\"message\":\"寫入 NVS 失敗\"}");
  }

  Serial.printf("[Portal] Saved STA credentials to NVS (SSID: \"%s\")\n", ssid.c_str());
  return sendJson(
      req, "200 OK",
      "{\"ok\":true,\"message\":\"Wi-Fi (STA) 設定已儲存至 NVS，請點擊下方「重新啟動 ESP32-S3」套用。\"}");
}

esp_err_t ConfigPortal::handleSaveAp(httpd_req_t* req) {
  if (!requireAuth(req)) {
    return ESP_OK;
  }

  String body;
  if (!readPostBody(req, body, kMaxSmallPostBodyLen)) {
    return sendJson(req, "400 Bad Request", "{\"ok\":false,\"message\":\"請求內容無效\"}");
  }
  const String ssid = getFormParam(body, "ssid");
  String password = getFormParam(body, "password");

  if (ssid.isEmpty() || ssid.length() > WifiConfigStore::kMaxSsidLen) {
    return sendJson(req, "400 Bad Request",
                    "{\"ok\":false,\"message\":\"AP 名稱不可為空且長度不可超過 32 bytes\"}");
  }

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
    return sendJson(req, "400 Bad Request",
                    "{\"ok\":false,\"message\":\"AP 密碼不可留空，長度須為 8 至 63 bytes\"}");
  }

  if (!store_.saveAp(ssid, password)) {
    return sendJson(req, "500 Internal Server Error",
                    "{\"ok\":false,\"message\":\"寫入 AP 設定至 NVS 失敗\"}");
  }

  Serial.printf("[Portal] Saved custom AP config to NVS (SSID: \"%s\")\n", ssid.c_str());
  return sendJson(req, "200 OK",
                  "{\"ok\":true,\"message\":\"AP 熱點設定已儲存至 NVS，重新啟動後即可套用。\"}");
}

esp_err_t ConfigPortal::handleSaveMode(httpd_req_t* req) {
  if (!requireAuth(req)) {
    return ESP_OK;
  }

  String body;
  if (!readPostBody(req, body, kMaxSmallPostBodyLen)) {
    return sendJson(req, "400 Bad Request", "{\"ok\":false,\"message\":\"請求內容無效\"}");
  }
  const String modeArg = getFormParam(body, "mode");
  WifiBootMode mode;
  if (modeArg == "ap") {
    mode = WifiBootMode::kAp;
  } else if (modeArg == "sta") {
    mode = WifiBootMode::kSta;
  } else {
    return sendJson(req, "400 Bad Request",
                    "{\"ok\":false,\"message\":\"無效的啟動模式，請選擇 sta 或 ap\"}");
  }

  if (!store_.saveMode(mode)) {
    return sendJson(req, "500 Internal Server Error",
                    "{\"ok\":false,\"message\":\"寫入啟動模式至 NVS 失敗\"}");
  }

  Serial.printf("[Portal] Saved boot mode to NVS: %s\n", modeArg.c_str());
  return sendJson(
      req, "200 OK",
      "{\"ok\":true,\"message\":\"啟動模式已儲存至 NVS，請點擊下方「重新啟動 ESP32-S3」套用。\"}");
}

esp_err_t ConfigPortal::handleSaveAuth(httpd_req_t* req) {
  if (!requireAuth(req)) {
    return ESP_OK;
  }

  String body;
  if (!readPostBody(req, body, kMaxSmallPostBodyLen)) {
    return sendJson(req, "400 Bad Request", "{\"ok\":false,\"message\":\"請求內容無效\"}");
  }
  const String password = getFormParam(body, "password");
  if (password.length() < SecurityConfigStore::kMinAuthPassLen ||
      password.length() > SecurityConfigStore::kMaxAuthPassLen) {
    return sendJson(req, "400 Bad Request",
                    "{\"ok\":false,\"message\":\"連線密碼長度須為 4 至 63 字元\"}");
  }
  if (!securityStore_.saveAuthPassword(password)) {
    return sendJson(req, "500 Internal Server Error",
                    "{\"ok\":false,\"message\":\"寫入連線密碼至 NVS 失敗\"}");
  }
  Serial.println("[Portal] Updated auth password in NVS.");
  return sendJson(req, "200 OK", "{\"ok\":true,\"message\":\"連線密碼已更新並立即生效。\"}");
}

esp_err_t ConfigPortal::handleSaveTls(httpd_req_t* req) {
  if (!requireAuth(req)) {
    return ESP_OK;
  }

  String body;
  if (!readPostBody(req, body, kMaxTlsPostBodyLen)) {
    return sendJson(req, "400 Bad Request", "{\"ok\":false,\"message\":\"憑證內容過大或無效\"}");
  }
  const String cert = getFormParam(body, "cert");
  const String key = getFormParam(body, "key");
  String err;
  if (!securityStore_.saveTlsCredentials(cert, key, err)) {
    String json = "{\"ok\":false,\"message\":\"";
    json += escapeJson(err);
    json += "\"}";
    return sendJson(req, "400 Bad Request", json);
  }
  Serial.println("[Portal] Saved validated TLS cert & key to NVS (reboot required).");
  return sendJson(
      req, "200 OK",
      "{\"ok\":true,\"message\":\"TLS 憑證與私鑰驗證通過並已儲存至 NVS，請點擊下方「重新啟動 ESP32-S3」啟用 HTTPS 與 wss://。\"}");
}

esp_err_t ConfigPortal::handleClearTls(httpd_req_t* req) {
  if (!requireAuth(req)) {
    return ESP_OK;
  }
  if (!securityStore_.clearTlsCredentials()) {
    return sendJson(req, "500 Internal Server Error",
                    "{\"ok\":false,\"message\":\"清除 TLS 憑證失敗\"}");
  }
  Serial.println("[Portal] Cleared TLS cert & key from NVS (reboot required).");
  return sendJson(
      req, "200 OK",
      "{\"ok\":true,\"message\":\"已清除 TLS 憑證，點擊「重新啟動 ESP32-S3」後將切回一般 HTTP 與 ws://。\"}");
}

esp_err_t ConfigPortal::handleClearWifi(httpd_req_t* req) {
  if (!requireAuth(req)) {
    return ESP_OK;
  }
  if (!store_.clearSta()) {
    return sendJson(req, "500 Internal Server Error",
                    "{\"ok\":false,\"message\":\"清除 STA 設定失敗\"}");
  }

  Serial.println("[Portal] Cleared NVS STA credentials (reboot required to take effect).");
  return sendJson(
      req, "200 OK",
      "{\"ok\":true,\"message\":\"已清除 Wi-Fi (STA) 設定，點擊「重新啟動 ESP32-S3」後將進入 AP 模式。\"}");
}

esp_err_t ConfigPortal::handleFactoryReset(httpd_req_t* req) {
  if (!requireAuth(req)) {
    return ESP_OK;
  }
  if (!store_.clearAll()) {
    return sendJson(req, "500 Internal Server Error",
                    "{\"ok\":false,\"message\":\"恢復出廠預設失敗\"}");
  }

  Serial.println("[Portal] Factory reset NVS Wi-Fi, AP, auth & TLS settings (reboot required).");
  return sendJson(
      req, "200 OK",
      "{\"ok\":true,\"message\":\"已恢復出廠預設（Wi-Fi、AP、密碼與 TLS 憑證皆已清除），請點擊「重新啟動 ESP32-S3」生效。\"}");
}

esp_err_t ConfigPortal::handleReboot(httpd_req_t* req) {
  if (!requireAuth(req)) {
    return ESP_OK;
  }
  Serial.println("[Portal] Reboot requested via web portal.");
  const esp_err_t err = sendJson(
      req, "200 OK", "{\"ok\":true,\"message\":\"ESP32-S3 正在重新啟動並套用新設定，請稍候...\"}");
  scheduleRestart();
  return err;
}

esp_err_t ConfigPortal::handleNotFound(httpd_req_t* req) {
  if (wifiManager_.isApMode()) {
    const String location =
        String(httpsActive_ ? "https://" : "http://") + wifiManager_.ip().toString() + "/";
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_set_hdr(req, "Location", location.c_str());
    return httpd_resp_send(req, "", 0);
  }

  httpd_resp_set_status(req, "404 Not Found");
  httpd_resp_set_type(req, "text/plain; charset=utf-8");
  return httpd_resp_sendstr(req, "Not Found");
}

void ConfigPortal::scheduleRestart() {
  restartAtMs_.store(millis() + kRestartDelayMs);
  restartPending_.store(true);
}

String ConfigPortal::urlDecode(const String& input) {
  String out;
  out.reserve(input.length());
  auto hexVal = [](char c) -> int {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
  };
  for (size_t i = 0; i < input.length(); ++i) {
    const char c = input.charAt(i);
    if (c == '+') {
      out += ' ';
    } else if (c == '%' && i + 2 < input.length()) {
      const int hi = hexVal(input.charAt(i + 1));
      const int lo = hexVal(input.charAt(i + 2));
      if (hi >= 0 && lo >= 0) {
        out += static_cast<char>((hi << 4) | lo);
        i += 2;
      } else {
        out += c;
      }
    } else {
      out += c;
    }
  }
  return out;
}

String ConfigPortal::getFormParam(const String& body, const char* key) {
  const String prefix = String(key) + "=";
  int start = 0;
  const int total = body.length();
  while (start <= total) {
    int end = body.indexOf('&', start);
    if (end < 0) {
      end = total;
    }
    const String pair = body.substring(start, end);
    if (pair.startsWith(prefix)) {
      return urlDecode(pair.substring(prefix.length()));
    }
    if (end == total) {
      break;
    }
    start = end + 1;
  }
  return "";
}

String ConfigPortal::toHex(const uint8_t* data, size_t len) {
  static constexpr char kHex[] = "0123456789abcdef";
  String out;
  out.reserve(len * 2);
  for (size_t i = 0; i < len; ++i) {
    out += kHex[(data[i] >> 4) & 0x0f];
    out += kHex[data[i] & 0x0f];
  }
  return out;
}

bool ConfigPortal::fromHex(const String& hex, uint8_t* out, size_t outLen) {
  if (hex.length() != outLen * 2) {
    return false;
  }
  auto decodeNibble = [](char c) -> int {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
  };
  for (size_t i = 0; i < outLen; ++i) {
    const int hi = decodeNibble(hex.charAt(i * 2));
    const int lo = decodeNibble(hex.charAt(i * 2 + 1));
    if (hi < 0 || lo < 0) {
      return false;
    }
    out[i] = static_cast<uint8_t>((hi << 4) | lo);
  }
  return true;
}

String ConfigPortal::extractCookieValue(const String& cookieHeader, const char* name) {
  const String prefix = String(name) + "=";
  int start = 0;
  const int total = cookieHeader.length();
  while (start < total) {
    while (start < total &&
           (cookieHeader.charAt(start) == ' ' || cookieHeader.charAt(start) == ';')) {
      ++start;
    }
    int end = cookieHeader.indexOf(';', start);
    if (end < 0) {
      end = total;
    }
    if (cookieHeader.substring(start, end).startsWith(prefix)) {
      String val = cookieHeader.substring(start + prefix.length(), end);
      val.trim();
      return val;
    }
    start = end + 1;
  }
  return "";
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
