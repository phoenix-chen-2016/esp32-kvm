import { CODE_TO_HID_USAGE, ModifierBit } from "./hid_keymap.js";
import { KeyboardController } from "./input_keyboard.js";
import { MouseController } from "./input_mouse.js";
import { VideoCapture } from "./video_capture.js";
import { WsClient } from "./ws_client.js";

const STORAGE_KEY_WS_URL = "esp32_kvm_ws_url";
const STORAGE_KEY_WS_PASS = "esp32_kvm_ws_pass";
const STORAGE_KEY_HIDE_CURSOR = "esp32_kvm_hide_cursor";
const DEFAULT_WS_URL = "wss://esp32-kvm.local/ws";

const elements = {
  // Video controls
  videoEl: /** @type {HTMLVideoElement} */ (document.getElementById("preview")),
  stageEl: /** @type {HTMLElement} */ (document.getElementById("stage")),
  placeholderEl: /** @type {HTMLElement} */ (document.getElementById("placeholder")),
  errorBanner: /** @type {HTMLElement} */ (document.getElementById("errorBanner")),
  videoSelect: /** @type {HTMLSelectElement} */ (document.getElementById("videoSelect")),
  audioSelect: /** @type {HTMLSelectElement} */ (document.getElementById("audioSelect")),
  resolutionSelect: /** @type {HTMLSelectElement} */ (document.getElementById("resolutionSelect")),
  scaleSelect: /** @type {HTMLSelectElement} */ (document.getElementById("scaleSelect")),
  refreshBtn: /** @type {HTMLButtonElement} */ (document.getElementById("refreshBtn")),
  startBtn: /** @type {HTMLButtonElement} */ (document.getElementById("startBtn")),
  stopBtn: /** @type {HTMLButtonElement} */ (document.getElementById("stopBtn")),
  snapshotBtn: /** @type {HTMLButtonElement} */ (document.getElementById("snapshotBtn")),
  fullscreenBtn: /** @type {HTMLButtonElement} */ (document.getElementById("fullscreenBtn")),
  statusDot: /** @type {HTMLElement} */ (document.getElementById("statusDot")),
  statusText: /** @type {HTMLElement} */ (document.getElementById("statusText")),

  // ESP32 WebSocket & HID controls
  wsUrlInput: /** @type {HTMLInputElement} */ (document.getElementById("wsUrlInput")),
  wsPasswordInput: /** @type {HTMLInputElement} */ (document.getElementById("wsPasswordInput")),
  wsConnectBtn: /** @type {HTMLButtonElement} */ (document.getElementById("wsConnectBtn")),
  wsDisconnectBtn: /** @type {HTMLButtonElement} */ (document.getElementById("wsDisconnectBtn")),
  wsStatusDot: /** @type {HTMLElement} */ (document.getElementById("wsStatusDot")),
  wsStatusText: /** @type {HTMLElement} */ (document.getElementById("wsStatusText")),
  wsRttText: /** @type {HTMLElement} */ (document.getElementById("wsRttText")),
  kvmActionBtns: /** @type {NodeListOf<HTMLButtonElement>} */ (
    document.querySelectorAll("[data-kvm-action]")
  ),
  keyCadBtn: /** @type {HTMLButtonElement} */ (document.getElementById("keyCadBtn")),
  keyAltTabBtn: /** @type {HTMLButtonElement} */ (document.getElementById("keyAltTabBtn")),
  keyWinBtn: /** @type {HTMLButtonElement} */ (document.getElementById("keyWinBtn")),
  keyEscBtn: /** @type {HTMLButtonElement} */ (document.getElementById("keyEscBtn")),
  pasteTextBtn: /** @type {HTMLButtonElement} */ (document.getElementById("pasteTextBtn")),
  releaseAllBtn: /** @type {HTMLButtonElement} */ (document.getElementById("releaseAllBtn")),
  hideCursorCheckbox: /** @type {HTMLInputElement} */ (
    document.getElementById("hideCursorCheckbox")
  ),
};

/** @param {string | null} message */
function setError(message) {
  elements.errorBanner.textContent = message ?? "";
  elements.errorBanner.style.display = message ? "block" : "none";
}

/** @param {boolean} live @param {string} text */
function setVideoStatus(live, text) {
  elements.statusDot.classList.toggle("live", live);
  elements.statusText.textContent = text;
}

/** @param {boolean} active */
function setPlaybackButtons(active) {
  elements.stopBtn.disabled = !active;
  elements.snapshotBtn.disabled = !active;
  elements.fullscreenBtn.disabled = !active;
  updateCursorVisibility();
}

function updateCursorVisibility() {
  const shouldHide =
    elements.hideCursorCheckbox.checked && wsClient.isConnected && videoCapture.isActive;
  elements.videoEl.classList.toggle("hide-cursor", shouldHide);
}

/**
 * @param {"disconnected" | "connecting" | "connected"} state
 * @param {string} [detail]
 */
function setWsStatus(state, detail) {
  const connected = state === "connected";
  const connecting = state === "connecting";

  elements.wsStatusDot.classList.toggle("live", connected);
  elements.wsStatusDot.classList.toggle("connecting", connecting);

  const label = connected
    ? "鍵鼠已連線"
    : connecting
      ? detail || "連線中..."
      : detail || "鍵鼠未連線";
  elements.wsStatusText.textContent = label;

  elements.wsConnectBtn.disabled = connected || connecting;
  elements.wsDisconnectBtn.disabled = !connected && !connecting;
  for (const btn of elements.kvmActionBtns) {
    btn.disabled = !connected;
  }
  updateCursorVisibility();
}

// 1. 初始化影像擷取模組
const videoCapture = new VideoCapture({
  videoEl: elements.videoEl,
  stageEl: elements.stageEl,
  placeholderEl: elements.placeholderEl,
  videoSelect: elements.videoSelect,
  audioSelect: elements.audioSelect,
  resolutionSelect: elements.resolutionSelect,
  scaleSelect: elements.scaleSelect,
  onStatus: setVideoStatus,
  onError: setError,
  onActiveChange: setPlaybackButtons,
});

// 2. 初始化 WebSocket 連線與鍵鼠輸入模組
const wsClient = new WsClient({
  onStateChange: (state, detail) => {
    setWsStatus(state, detail);
    if (state === "disconnected") {
      mouseController.resetButtons();
    }
  },
  onRtt: (rttMs) => {
    elements.wsRttText.textContent = rttMs !== null ? `· ${rttMs} ms` : "";
  },
});

const sendBinary = (payload) => wsClient.send(payload);
const isControlEnabled = () => wsClient.isConnected;

const mouseController = new MouseController({
  videoEl: elements.videoEl,
  send: sendBinary,
  isEnabled: isControlEnabled,
});

const keyboardController = new KeyboardController({
  send: sendBinary,
  isEnabled: isControlEnabled,
});

// 3. 綁定影像工具列事件
const restartVideoIfActive = () => {
  if (videoCapture.isActive) {
    videoCapture.start();
  }
};

elements.startBtn.addEventListener("click", () => videoCapture.start());
elements.stopBtn.addEventListener("click", () => videoCapture.stop());
elements.refreshBtn.addEventListener("click", () => videoCapture.listDevices(true));
elements.snapshotBtn.addEventListener("click", () => videoCapture.takeSnapshot());
elements.fullscreenBtn.addEventListener("click", () => videoCapture.toggleFullscreen());

elements.videoSelect.addEventListener("change", restartVideoIfActive);
elements.resolutionSelect.addEventListener("change", restartVideoIfActive);
elements.audioSelect.addEventListener("change", restartVideoIfActive);
elements.scaleSelect.addEventListener("change", () => videoCapture.applyScaleMode());

// 4. 綁定 ESP32 連線與快捷鍵事件
const savedUrl = localStorage.getItem(STORAGE_KEY_WS_URL);
elements.wsUrlInput.value = savedUrl || DEFAULT_WS_URL;
const savedPass = sessionStorage.getItem(STORAGE_KEY_WS_PASS);
if (savedPass !== null) {
  elements.wsPasswordInput.value = savedPass;
}

const connectEsp32 = () => {
  const url = elements.wsUrlInput.value.trim() || DEFAULT_WS_URL;
  const password = elements.wsPasswordInput.value;
  if (!password) {
    setWsStatus("disconnected", "請輸入連線密碼");
    elements.wsPasswordInput.focus();
    return;
  }
  elements.wsUrlInput.value = url;
  localStorage.setItem(STORAGE_KEY_WS_URL, url);
  sessionStorage.setItem(STORAGE_KEY_WS_PASS, password);
  wsClient.connect(url, password);
};

elements.wsConnectBtn.addEventListener("click", connectEsp32);
elements.wsDisconnectBtn.addEventListener("click", () => wsClient.disconnect());
const connectOnEnter = (event) => {
  if (event.key === "Enter") {
    connectEsp32();
  }
};
elements.wsUrlInput.addEventListener("keydown", connectOnEnter);
elements.wsPasswordInput.addEventListener("keydown", connectOnEnter);

elements.keyCadBtn.addEventListener("click", () => {
  keyboardController.sendCombo(
    ModifierBit.LEFT_CTRL | ModifierBit.LEFT_ALT,
    [CODE_TO_HID_USAGE.Delete],
  );
});

elements.keyAltTabBtn.addEventListener("click", () => {
  keyboardController.sendCombo(ModifierBit.LEFT_ALT, [CODE_TO_HID_USAGE.Tab]);
});

elements.keyWinBtn.addEventListener("click", () => {
  keyboardController.sendCombo(ModifierBit.LEFT_META, []);
});

elements.keyEscBtn.addEventListener("click", () => {
  keyboardController.sendCombo(0, [CODE_TO_HID_USAGE.Escape]);
});

elements.pasteTextBtn.addEventListener("click", () => {
  const text = window.prompt("輸入要傳送至目標主機的純文字（僅支援 ASCII 英文與符號）：");
  if (text) {
    keyboardController.typeText(text);
  }
});

elements.releaseAllBtn.addEventListener("click", () => {
  mouseController.resetButtons();
  keyboardController.releaseAll();
});

const savedHideCursor = localStorage.getItem(STORAGE_KEY_HIDE_CURSOR);
if (savedHideCursor !== null) {
  elements.hideCursorCheckbox.checked = savedHideCursor === "true";
}
elements.hideCursorCheckbox.addEventListener("change", () => {
  localStorage.setItem(STORAGE_KEY_HIDE_CURSOR, String(elements.hideCursorCheckbox.checked));
  updateCursorVisibility();
});

// 5. 啟動各模組
mouseController.attach();
keyboardController.attach();
videoCapture.init();
