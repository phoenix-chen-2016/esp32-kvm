export const PacketType = Object.freeze({
  ABS_MOUSE: 0x01,
  KEYBOARD: 0x02,
  RELEASE_ALL: 0x03,
  PING: 0x04,
  AUTH_CHALLENGE: 0x10,
  AUTH_RESPONSE: 0x11,
  AUTH_RESULT: 0x12,
});

export const AuthStatus = Object.freeze({
  OK: 0x00,
  INVALID_CREDENTIALS: 0x01,
  TIMEOUT: 0x02,
  SUPERSEDED: 0x03,
  UNAUTHORIZED: 0x04,
});

export const AUTH_NONCE_SIZE = 16;
export const AUTH_DIGEST_SIZE = 32;

export const ABS_MOUSE_MAX = 32767;
export const MOUSE_BUTTON_MASK = 0x07;
export const KEYBOARD_KEY_COUNT = 6;

/**
 * 將數值限制在 [min, max] 整數範圍內。
 * @param {number} value
 * @param {number} min
 * @param {number} max
 * @returns {number}
 */
function clampInt(value, min, max) {
  if (!Number.isFinite(value)) return min;
  return Math.max(min, Math.min(max, Math.round(value)));
}

/**
 * 編碼絕對座標滑鼠封包（7 bytes）：
 * [0x01, buttons, x_lo, x_hi, y_lo, y_hi, wheel]
 * @param {object} state
 * @param {number} state.buttons - bit0=左鍵, bit1=右鍵, bit2=中鍵
 * @param {number} state.x - 0..32767
 * @param {number} state.y - 0..32767
 * @param {number} [state.wheel=0] - -127..127
 * @returns {Uint8Array}
 */
export function encodeAbsMouse({ buttons, x, y, wheel = 0 }) {
  const buf = new ArrayBuffer(7);
  const view = new DataView(buf);
  view.setUint8(0, PacketType.ABS_MOUSE);
  view.setUint8(1, (buttons ?? 0) & MOUSE_BUTTON_MASK);
  view.setUint16(2, clampInt(x, 0, ABS_MOUSE_MAX), true);
  view.setUint16(4, clampInt(y, 0, ABS_MOUSE_MAX), true);
  view.setInt8(6, clampInt(wheel, -127, 127));
  return new Uint8Array(buf);
}

/**
 * 編碼 6-KRO 鍵盤封包（9 bytes）：
 * [0x02, modifiers, 0x00, k0, k1, k2, k3, k4, k5]
 * @param {number} modifiers
 * @param {ArrayLike<number>} keys
 * @returns {Uint8Array}
 */
export function encodeKeyboard(modifiers, keys = []) {
  const bytes = new Uint8Array(9);
  bytes[0] = PacketType.KEYBOARD;
  bytes[1] = modifiers & 0xff;
  bytes[2] = 0x00;
  const count = Math.min(keys.length, KEYBOARD_KEY_COUNT);
  for (let i = 0; i < count; i++) {
    bytes[3 + i] = keys[i] & 0xff;
  }
  return bytes;
}

/**
 * 編碼釋放所有按鍵封包（1 byte）：[0x03]
 * @returns {Uint8Array}
 */
export function encodeReleaseAll() {
  return new Uint8Array([PacketType.RELEASE_ALL]);
}

/**
 * 編碼 Ping 封包（5 bytes）：[0x04, t0, t1, t2, t3]
 * @param {number} timestampMs
 * @returns {Uint8Array}
 */
export function encodePing(timestampMs) {
  const buf = new ArrayBuffer(5);
  const view = new DataView(buf);
  view.setUint8(0, PacketType.PING);
  view.setUint32(1, Math.trunc(timestampMs) >>> 0, true);
  return new Uint8Array(buf);
}

/**
 * 解析伺服器回傳的 Pong 封包，取出原本送出的時間戳記。
 * @param {ArrayBuffer | Uint8Array} data
 * @returns {number | null}
 */
export function decodePong(data) {
  const bytes = data instanceof Uint8Array ? data : new Uint8Array(data);
  if (bytes.byteLength !== 5 || bytes[0] !== PacketType.PING) {
    return null;
  }
  const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  return view.getUint32(1, true);
}

/**
 * 解析伺服器傳來的 AuthChallenge 封包（17 bytes）：[0x10, nonce[16]]
 * @param {ArrayBuffer | Uint8Array} data
 * @returns {Uint8Array | null}
 */
export function decodeAuthChallenge(data) {
  const bytes = data instanceof Uint8Array ? data : new Uint8Array(data);
  if (bytes.byteLength !== 1 + AUTH_NONCE_SIZE || bytes[0] !== PacketType.AUTH_CHALLENGE) {
    return null;
  }
  return bytes.slice(1);
}

/**
 * 編碼 AuthResponse 封包（33 bytes）：[0x11, hmac_sha256[32]]
 * @param {Uint8Array} digest
 * @returns {Uint8Array}
 */
export function encodeAuthResponse(digest) {
  if (!(digest instanceof Uint8Array) || digest.byteLength !== AUTH_DIGEST_SIZE) {
    throw new Error("AuthResponse digest must be 32 bytes");
  }
  const out = new Uint8Array(1 + AUTH_DIGEST_SIZE);
  out[0] = PacketType.AUTH_RESPONSE;
  out.set(digest, 1);
  return out;
}

/**
 * 解析伺服器傳來的 AuthResult 封包（2 bytes）：[0x12, status]
 * @param {ArrayBuffer | Uint8Array} data
 * @returns {number | null}
 */
export function decodeAuthResult(data) {
  const bytes = data instanceof Uint8Array ? data : new Uint8Array(data);
  if (bytes.byteLength !== 2 || bytes[0] !== PacketType.AUTH_RESULT) {
    return null;
  }
  return bytes[1];
}
