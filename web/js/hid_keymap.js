/** USB HID Keyboard Modifier 位元遮罩 */
export const ModifierBit = Object.freeze({
  LEFT_CTRL: 0x01,
  LEFT_SHIFT: 0x02,
  LEFT_ALT: 0x04,
  LEFT_META: 0x08,
  RIGHT_CTRL: 0x10,
  RIGHT_SHIFT: 0x20,
  RIGHT_ALT: 0x40,
  RIGHT_META: 0x80,
});

/** KeyboardEvent.code → Modifier 位元 */
export const MODIFIER_CODE_TO_BIT = Object.freeze({
  ControlLeft: ModifierBit.LEFT_CTRL,
  ShiftLeft: ModifierBit.LEFT_SHIFT,
  AltLeft: ModifierBit.LEFT_ALT,
  MetaLeft: ModifierBit.LEFT_META,
  ControlRight: ModifierBit.RIGHT_CTRL,
  ShiftRight: ModifierBit.RIGHT_SHIFT,
  AltRight: ModifierBit.RIGHT_ALT,
  MetaRight: ModifierBit.RIGHT_META,
});

/** KeyboardEvent.code → USB HID Usage ID (Usage Page 0x07) */
export const CODE_TO_HID_USAGE = Object.freeze({
  // Letters A-Z (0x04..0x1D)
  KeyA: 0x04, KeyB: 0x05, KeyC: 0x06, KeyD: 0x07, KeyE: 0x08, KeyF: 0x09,
  KeyG: 0x0a, KeyH: 0x0b, KeyI: 0x0c, KeyJ: 0x0d, KeyK: 0x0e, KeyL: 0x0f,
  KeyM: 0x10, KeyN: 0x11, KeyO: 0x12, KeyP: 0x13, KeyQ: 0x14, KeyR: 0x15,
  KeyS: 0x16, KeyT: 0x17, KeyU: 0x18, KeyV: 0x19, KeyW: 0x1a, KeyX: 0x1b,
  KeyY: 0x1c, KeyZ: 0x1d,

  // Digits 1-0 (0x1E..0x27)
  Digit1: 0x1e, Digit2: 0x1f, Digit3: 0x20, Digit4: 0x21, Digit5: 0x22,
  Digit6: 0x23, Digit7: 0x24, Digit8: 0x25, Digit9: 0x26, Digit0: 0x27,

  // Control & whitespace
  Enter: 0x28,
  Escape: 0x29,
  Backspace: 0x2a,
  Tab: 0x2b,
  Space: 0x2c,

  // Punctuation
  Minus: 0x2d,
  Equal: 0x2e,
  BracketLeft: 0x2f,
  BracketRight: 0x30,
  Backslash: 0x31,
  Semicolon: 0x33,
  Quote: 0x34,
  Backquote: 0x35,
  Comma: 0x36,
  Period: 0x37,
  Slash: 0x38,
  CapsLock: 0x39,

  // Function keys F1-F12
  F1: 0x3a, F2: 0x3b, F3: 0x3c, F4: 0x3d, F5: 0x3e, F6: 0x3f,
  F7: 0x40, F8: 0x41, F9: 0x42, F10: 0x43, F11: 0x44, F12: 0x45,

  // Navigation & editing
  PrintScreen: 0x46,
  ScrollLock: 0x47,
  Pause: 0x48,
  Insert: 0x49,
  Home: 0x4a,
  PageUp: 0x4b,
  Delete: 0x4c,
  End: 0x4d,
  PageDown: 0x4e,
  ArrowRight: 0x4f,
  ArrowLeft: 0x50,
  ArrowDown: 0x51,
  ArrowUp: 0x52,

  // Numpad
  NumLock: 0x53,
  NumpadDivide: 0x54,
  NumpadMultiply: 0x55,
  NumpadSubtract: 0x56,
  NumpadAdd: 0x57,
  NumpadEnter: 0x58,
  Numpad1: 0x59, Numpad2: 0x5a, Numpad3: 0x5b,
  Numpad4: 0x5c, Numpad5: 0x5d, Numpad6: 0x5e,
  Numpad7: 0x5f, Numpad8: 0x60, Numpad9: 0x61,
  Numpad0: 0x62,
  NumpadDecimal: 0x63,

  // Application / Menu key
  ContextMenu: 0x65,
});

/** US 鍵盤配置：未按 Shift 的符號表 */
const ASCII_UNSHIFTED = Object.freeze({
  " ": 0x2c,
  "-": 0x2d,
  "=": 0x2e,
  "[": 0x2f,
  "]": 0x30,
  "\\": 0x31,
  ";": 0x33,
  "'": 0x34,
  "`": 0x35,
  ",": 0x36,
  ".": 0x37,
  "/": 0x38,
  "\n": 0x28,
  "\t": 0x2b,
});

/** US 鍵盤配置：需按 Shift 的符號表 */
const ASCII_SHIFTED = Object.freeze({
  "!": 0x1e,
  "@": 0x1f,
  "#": 0x20,
  "$": 0x21,
  "%": 0x22,
  "^": 0x23,
  "&": 0x24,
  "*": 0x25,
  "(": 0x26,
  ")": 0x27,
  "_": 0x2d,
  "+": 0x2e,
  "{": 0x2f,
  "}": 0x30,
  "|": 0x31,
  ":": 0x33,
  '"': 0x34,
  "~": 0x35,
  "<": 0x36,
  ">": 0x37,
  "?": 0x38,
});

/**
 * 將單一 ASCII 字元轉換為 USB HID 按鍵組合（供純文字貼上巨集使用）。
 * @param {string} ch
 * @returns {{ modifiers: number, usage: number } | null}
 */
export function asciiToHidKey(ch) {
  if (!ch || ch.length !== 1) return null;

  const code = ch.charCodeAt(0);
  if (code >= 0x61 && code <= 0x7a) {
    // a-z
    return { modifiers: 0, usage: 0x04 + (code - 0x61) };
  }
  if (code >= 0x41 && code <= 0x5a) {
    // A-Z
    return { modifiers: ModifierBit.LEFT_SHIFT, usage: 0x04 + (code - 0x41) };
  }
  if (code >= 0x31 && code <= 0x39) {
    // 1-9
    return { modifiers: 0, usage: 0x1e + (code - 0x31) };
  }
  if (ch === "0") {
    return { modifiers: 0, usage: 0x27 };
  }
  if (ch in ASCII_UNSHIFTED) {
    return { modifiers: 0, usage: ASCII_UNSHIFTED[ch] };
  }
  if (ch in ASCII_SHIFTED) {
    return { modifiers: ModifierBit.LEFT_SHIFT, usage: ASCII_SHIFTED[ch] };
  }
  return null;
}
