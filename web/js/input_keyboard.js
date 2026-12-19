import {
  CODE_TO_HID_USAGE,
  MODIFIER_CODE_TO_BIT,
  asciiToHidKey,
} from "./hid_keymap.js";
import { KEYBOARD_KEY_COUNT, encodeKeyboard, encodeReleaseAll } from "./protocol.js";

/**
 * 純邏輯 6-KRO 鍵盤狀態追蹤器（不依賴 DOM，便於單元測試）。
 */
export class KeyboardState {
  #modifiers = 0;
  /** @type {number[]} */
  #keys = [];

  /**
   * 處理按鍵按下；若狀態有變化則回傳 true。
   * @param {string} code - KeyboardEvent.code
   * @returns {boolean}
   */
  keyDown(code) {
    if (code in MODIFIER_CODE_TO_BIT) {
      const next = this.#modifiers | MODIFIER_CODE_TO_BIT[code];
      if (next === this.#modifiers) return false;
      this.#modifiers = next;
      return true;
    }

    const usage = CODE_TO_HID_USAGE[code];
    if (usage === undefined) return false;
    if (this.#keys.includes(usage)) return false;
    if (this.#keys.length >= KEYBOARD_KEY_COUNT) return false;

    this.#keys.push(usage);
    return true;
  }

  /**
   * 處理按鍵放開；若狀態有變化則回傳 true。
   * @param {string} code - KeyboardEvent.code
   * @returns {boolean}
   */
  keyUp(code) {
    if (code in MODIFIER_CODE_TO_BIT) {
      const next = this.#modifiers & ~MODIFIER_CODE_TO_BIT[code];
      if (next === this.#modifiers) return false;
      this.#modifiers = next;
      return true;
    }

    const usage = CODE_TO_HID_USAGE[code];
    if (usage === undefined) return false;
    const idx = this.#keys.indexOf(usage);
    if (idx === -1) return false;

    this.#keys.splice(idx, 1);
    return true;
  }

  /** 清空所有按鍵與修飾鍵；若原本非空則回傳 true。 */
  reset() {
    if (this.#modifiers === 0 && this.#keys.length === 0) return false;
    this.#modifiers = 0;
    this.#keys = [];
    return true;
  }

  get isEmpty() {
    return this.#modifiers === 0 && this.#keys.length === 0;
  }

  /** @returns {{ modifiers: number, keys: number[] }} */
  getReport() {
    return {
      modifiers: this.#modifiers,
      keys: [...this.#keys],
    };
  }
}

/**
 * 檢查目標元素是否為表單輸入元件，避免攔截使用者輸入 WebSocket URL 等操作。
 * @param {EventTarget | null} target
 * @returns {boolean}
 */
function isEditableTarget(target) {
  if (!(target instanceof HTMLElement)) return false;
  const tag = target.tagName;
  return tag === "INPUT" || tag === "TEXTAREA" || tag === "SELECT" || target.isContentEditable;
}

/** @param {number} ms */
function sleep(ms) {
  return new Promise((resolve) => setTimeout(resolve, ms));
}

/**
 * 監聽瀏覽器鍵盤事件並透過 WebSocket 送出 6-KRO HID 封包。
 */
export class KeyboardController {
  #state = new KeyboardState();
  /** @type {(payload: Uint8Array) => boolean} */
  #send;
  /** @type {() => boolean} */
  #isEnabled;
  #typingMacro = false;

  /**
   * @param {object} options
   * @param {(payload: Uint8Array) => boolean} options.send
   * @param {() => boolean} options.isEnabled
   */
  constructor({ send, isEnabled }) {
    this.#send = send;
    this.#isEnabled = isEnabled;
  }

  attach() {
    window.addEventListener("keydown", this.#onKeyDown);
    window.addEventListener("keyup", this.#onKeyUp);
    window.addEventListener("blur", this.#onWindowBlur);
    document.addEventListener("visibilitychange", this.#onVisibilityChange);
  }

  releaseAll() {
    this.#state.reset();
    this.#send(encodeReleaseAll());
  }

  /**
   * 送出單次組合鍵（例如 Ctrl+Alt+Del、Alt+Tab、Win、Esc）。
   * @param {number} modifiers
   * @param {number[]} usages
   * @param {number} [holdMs=50]
   */
  async sendCombo(modifiers, usages = [], holdMs = 50) {
    if (!this.#isEnabled()) return;
    this.#send(encodeKeyboard(modifiers, usages));
    await sleep(holdMs);
    this.#send(encodeKeyboard(0, []));
  }

  /**
   * 逐字送出純 ASCII 文字（換行轉 Enter）。
   * @param {string} text
   * @param {number} [delayMs=25]
   */
  async typeText(text, delayMs = 25) {
    if (!this.#isEnabled() || this.#typingMacro || !text) return;
    this.#typingMacro = true;
    try {
      const normalized = text.replace(/\r\n/g, "\n").replace(/\r/g, "\n");
      for (const ch of normalized) {
        if (!this.#isEnabled()) break;
        const mapped = asciiToHidKey(ch);
        if (!mapped) continue;
        this.#send(encodeKeyboard(mapped.modifiers, [mapped.usage]));
        await sleep(delayMs);
        this.#send(encodeKeyboard(0, []));
        await sleep(delayMs);
      }
    } finally {
      this.#typingMacro = false;
    }
  }

  #emitCurrentReport() {
    const { modifiers, keys } = this.#state.getReport();
    this.#send(encodeKeyboard(modifiers, keys));
  }

  /** @param {KeyboardEvent} event */
  #onKeyDown = (event) => {
    if (!this.#isEnabled() || isEditableTarget(event.target)) return;

    const handled =
      event.code in MODIFIER_CODE_TO_BIT || event.code in CODE_TO_HID_USAGE;
    if (!handled) return;

    event.preventDefault();
    if (this.#state.keyDown(event.code)) {
      this.#emitCurrentReport();
    }
  };

  /** @param {KeyboardEvent} event */
  #onKeyUp = (event) => {
    if (!this.#isEnabled() || isEditableTarget(event.target)) return;

    const handled =
      event.code in MODIFIER_CODE_TO_BIT || event.code in CODE_TO_HID_USAGE;
    if (!handled) return;

    event.preventDefault();
    if (this.#state.keyUp(event.code)) {
      this.#emitCurrentReport();
    }
  };

  #onWindowBlur = () => {
    if (!this.#state.isEmpty) {
      this.releaseAll();
    }
  };

  #onVisibilityChange = () => {
    if (document.hidden && !this.#state.isEmpty) {
      this.releaseAll();
    }
  };
}
