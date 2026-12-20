import { hmacSha256 } from "./crypto.js";
import {
  AuthStatus,
  PacketType,
  decodeAuthChallenge,
  decodeAuthResult,
  decodePong,
  encodeAuthResponse,
  encodePing,
} from "./protocol.js";

const DEFAULT_PING_INTERVAL_MS = 2000;
const MDNS_RETRY_DELAY_MS = 300;

/** @param {string} url */
function isMdnsUrl(url) {
  try {
    return new URL(url).hostname.toLowerCase().endsWith(".local");
  } catch {
    return false;
  }
}

/**
 * 管理與 ESP32-S3 的 Binary WebSocket (ws:// / wss://) 連線、
 * HMAC-SHA256 Challenge-Response 驗證與 RTT 延遲量測。
 */
export class WsClient {
  /** @type {WebSocket | null} */
  #socket = null;
  /** @type {boolean} */
  #authenticated = false;
  /** @type {string | undefined} */
  #closeDetail = undefined;
  /** @type {number | null} */
  #pingTimer = null;
  /** @type {number | null} */
  #retryTimer = null;
  /** @type {(state: "disconnected" | "connecting" | "connected", detail?: string) => void} */
  #onStateChange;
  /** @type {(rttMs: number | null) => void} */
  #onRtt;

  /**
   * @param {object} options
   * @param {(state: "disconnected" | "connecting" | "connected", detail?: string) => void} options.onStateChange
   * @param {(rttMs: number | null) => void} options.onRtt
   */
  constructor({ onStateChange, onRtt }) {
    this.#onStateChange = onStateChange;
    this.#onRtt = onRtt;
  }

  get isConnected() {
    return (
      this.#authenticated &&
      this.#socket !== null &&
      this.#socket.readyState === WebSocket.OPEN
    );
  }

  /**
   * @param {string} url
   * @param {string} password
   */
  connect(url, password = "") {
    this.disconnect();
    this.#openSocket(url, password, isMdnsUrl(url) ? 1 : 0);
  }

  /**
   * @param {string} url
   * @param {string} password
   * @param {number} retriesLeft
   */
  #openSocket(url, password, retriesLeft) {
    let socket;
    try {
      socket = new WebSocket(url);
    } catch (err) {
      const msg = err instanceof Error ? err.message : String(err);
      this.#onStateChange("disconnected", `URL 無效：${msg}`);
      return;
    }

    let opened = false;
    socket.binaryType = "arraybuffer";
    this.#socket = socket;
    this.#authenticated = false;
    this.#closeDetail = undefined;
    this.#onStateChange("connecting", "連線中...");

    socket.addEventListener("open", () => {
      if (this.#socket !== socket) return;
      opened = true;
      this.#onStateChange("connecting", "驗證中...");
      // 主動向伺服器請求 16-byte 隨機 Challenge Nonce
      socket.send(new Uint8Array([PacketType.AUTH_CHALLENGE]));
    });

    socket.addEventListener("message", (event) => {
      if (this.#socket !== socket || !(event.data instanceof ArrayBuffer)) return;

      const challenge = decodeAuthChallenge(event.data);
      if (challenge !== null) {
        const digest = hmacSha256(password, challenge);
        socket.send(encodeAuthResponse(digest));
        return;
      }

      const authResult = decodeAuthResult(event.data);
      if (authResult !== null) {
        this.#handleAuthResult(socket, authResult);
        return;
      }

      if (!this.#authenticated) return;

      const sentAt = decodePong(event.data);
      if (sentAt === null) return;
      const now = Math.trunc(performance.now()) >>> 0;
      const rtt = (now - sentAt) >>> 0;
      if (rtt < 60_000) {
        this.#onRtt(rtt);
      }
    });

    socket.addEventListener("error", () => {
      if (this.#socket !== socket) return;
      if (!this.#closeDetail) {
        const isTls = url.trim().toLowerCase().startsWith("wss://");
        this.#closeDetail = isTls
          ? "TLS 連線失敗（若用自簽憑證請先信任）"
          : "連線失敗";
      }
    });

    socket.addEventListener("close", () => {
      if (this.#socket !== socket) return;
      const detail = this.#closeDetail;
      this.#stopPingLoop();
      this.#socket = null;
      this.#authenticated = false;
      this.#closeDetail = undefined;
      this.#onRtt(null);

      // Windows 解析 .local (mDNS) 首次常會冷啟動失敗，尚未建立連線前自動重試一次
      if (!opened && retriesLeft > 0) {
        this.#onStateChange("connecting", "重試連線中...");
        this.#retryTimer = window.setTimeout(() => {
          this.#retryTimer = null;
          this.#openSocket(url, password, retriesLeft - 1);
        }, MDNS_RETRY_DELAY_MS);
        return;
      }

      this.#onStateChange("disconnected", detail);
    });
  }

  disconnect() {
    this.#stopPingLoop();
    if (this.#retryTimer !== null) {
      window.clearTimeout(this.#retryTimer);
      this.#retryTimer = null;
    }
    this.#authenticated = false;
    this.#closeDetail = undefined;
    if (this.#socket) {
      const sock = this.#socket;
      this.#socket = null;
      sock.close();
    }
    this.#onRtt(null);
    this.#onStateChange("disconnected");
  }

  /** @param {Uint8Array} payload */
  send(payload) {
    if (!this.isConnected) return false;
    this.#socket.send(payload);
    return true;
  }

  /**
   * @param {WebSocket} socket
   * @param {number} status
   */
  #handleAuthResult(socket, status) {
    if (status === AuthStatus.OK) {
      this.#authenticated = true;
      this.#onStateChange("connected");
      this.#startPingLoop();
      return;
    }

    const reasonMap = {
      [AuthStatus.INVALID_CREDENTIALS]: "密碼錯誤",
      [AuthStatus.TIMEOUT]: "驗證逾時",
      [AuthStatus.SUPERSEDED]: "已被其他裝置接管",
      [AuthStatus.UNAUTHORIZED]: "未通過驗證",
    };
    this.#authenticated = false;
    this.#closeDetail = reasonMap[status] || `驗證失敗 (${status})`;
    this.#stopPingLoop();
    socket.close();
  }

  #startPingLoop() {
    this.#stopPingLoop();
    const sendPing = () => {
      this.send(encodePing(performance.now()));
    };
    sendPing();
    this.#pingTimer = window.setInterval(sendPing, DEFAULT_PING_INTERVAL_MS);
  }

  #stopPingLoop() {
    if (this.#pingTimer !== null) {
      window.clearInterval(this.#pingTimer);
      this.#pingTimer = null;
    }
  }
}
