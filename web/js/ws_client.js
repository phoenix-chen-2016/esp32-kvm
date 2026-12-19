import { decodePong, encodePing } from "./protocol.js";

const DEFAULT_PING_INTERVAL_MS = 2000;

/**
 * 管理與 ESP32-S3 的 Binary WebSocket 連線與 RTT 延遲量測。
 */
export class WsClient {
  /** @type {WebSocket | null} */
  #socket = null;
  /** @type {number | null} */
  #pingTimer = null;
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
    return this.#socket !== null && this.#socket.readyState === WebSocket.OPEN;
  }

  /** @param {string} url */
  connect(url) {
    this.disconnect();

    let socket;
    try {
      socket = new WebSocket(url);
    } catch (err) {
      const msg = err instanceof Error ? err.message : String(err);
      this.#onStateChange("disconnected", `URL 無效：${msg}`);
      return;
    }

    socket.binaryType = "arraybuffer";
    this.#socket = socket;
    this.#onStateChange("connecting");

    socket.addEventListener("open", () => {
      if (this.#socket !== socket) return;
      this.#onStateChange("connected");
      this.#startPingLoop();
    });

    socket.addEventListener("message", (event) => {
      if (!(event.data instanceof ArrayBuffer)) return;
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
      this.#onStateChange("disconnected", "連線失敗");
    });

    socket.addEventListener("close", () => {
      if (this.#socket !== socket) return;
      this.#stopPingLoop();
      this.#socket = null;
      this.#onRtt(null);
      this.#onStateChange("disconnected");
    });
  }

  disconnect() {
    this.#stopPingLoop();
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
