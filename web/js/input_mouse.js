import { ABS_MOUSE_MAX, MOUSE_BUTTON_MASK, encodeAbsMouse } from "./protocol.js";

/**
 * 計算 <video> 實際顯示影像的有效區域（自動扣除 object-fit: contain 的黑邊）。
 * @param {{ left: number, top: number, width: number, height: number }} elemRect
 * @param {number} videoWidth
 * @param {number} videoHeight
 * @param {string} [objectFit="contain"]
 * @returns {{ left: number, top: number, width: number, height: number } | null}
 */
export function computeVideoContentRect(elemRect, videoWidth, videoHeight, objectFit = "contain") {
  if (
    !elemRect ||
    elemRect.width <= 0 ||
    elemRect.height <= 0 ||
    videoWidth <= 0 ||
    videoHeight <= 0
  ) {
    return null;
  }

  if (objectFit !== "contain") {
    return {
      left: elemRect.left,
      top: elemRect.top,
      width: elemRect.width,
      height: elemRect.height,
    };
  }

  const videoAspect = videoWidth / videoHeight;
  const elemAspect = elemRect.width / elemRect.height;

  if (elemAspect > videoAspect) {
    // 左右黑邊（pillarbox）
    const height = elemRect.height;
    const width = height * videoAspect;
    return {
      left: elemRect.left + (elemRect.width - width) / 2,
      top: elemRect.top,
      width,
      height,
    };
  }

  // 上下黑邊（letterbox）
  const width = elemRect.width;
  const height = width / videoAspect;
  return {
    left: elemRect.left,
    top: elemRect.top + (elemRect.height - height) / 2,
    width,
    height,
  };
}

/**
 * 將滑鼠 clientX/clientY 換算為目標主機的絕對座標 (0..32767)。
 * @param {number} clientX
 * @param {number} clientY
 * @param {{ left: number, top: number, width: number, height: number } | null} contentRect
 * @param {{ clampOutside?: boolean }} [options]
 * @returns {{ x: number, y: number } | null}
 */
export function mapClientToAbsCoords(clientX, clientY, contentRect, options = {}) {
  if (!contentRect || contentRect.width <= 0 || contentRect.height <= 0) {
    return null;
  }

  const normX = (clientX - contentRect.left) / contentRect.width;
  const normY = (clientY - contentRect.top) / contentRect.height;

  const isOutside = normX < 0 || normX > 1 || normY < 0 || normY > 1;
  if (isOutside && !options.clampOutside) {
    return null;
  }

  const clampedX = Math.max(0, Math.min(1, normX));
  const clampedY = Math.max(0, Math.min(1, normY));

  return {
    x: Math.round(clampedX * ABS_MOUSE_MAX),
    y: Math.round(clampedY * ABS_MOUSE_MAX),
  };
}

/**
 * 將瀏覽器 WheelEvent.deltaY 轉為 USB HID 滾輪值（正值向上、負值向下）。
 * @param {number} deltaY
 * @returns {number}
 */
export function wheelDeltaToHidStep(deltaY) {
  if (!deltaY) return 0;
  return deltaY < 0 ? 1 : -1;
}

/**
 * 監聽 <video> 上的滑鼠指標與滾輪事件，節流送出絕對座標 HID 封包。
 */
export class MouseController {
  /** @type {HTMLVideoElement} */
  #videoEl;
  /** @type {(payload: Uint8Array) => boolean} */
  #send;
  /** @type {() => boolean} */
  #isEnabled;
  #minMoveIntervalMs;

  #lastMoveSentAt = 0;
  #lastX = 0;
  #lastY = 0;
  #buttons = 0;

  /**
   * @param {object} options
   * @param {HTMLVideoElement} options.videoEl
   * @param {(payload: Uint8Array) => boolean} options.send
   * @param {() => boolean} options.isEnabled
   * @param {number} [options.minMoveIntervalMs=12]
   */
  constructor({ videoEl, send, isEnabled, minMoveIntervalMs = 12 }) {
    this.#videoEl = videoEl;
    this.#send = send;
    this.#isEnabled = isEnabled;
    this.#minMoveIntervalMs = minMoveIntervalMs;
  }

  attach() {
    this.#videoEl.addEventListener("pointermove", this.#onPointerMove);
    this.#videoEl.addEventListener("pointerdown", this.#onPointerDown);
    this.#videoEl.addEventListener("pointerup", this.#onPointerUp);
    this.#videoEl.addEventListener("pointercancel", this.#onPointerUp);
    this.#videoEl.addEventListener("wheel", this.#onWheel, { passive: false });
    this.#videoEl.addEventListener("contextmenu", this.#onContextMenu);
  }

  resetButtons() {
    this.#buttons = 0;
  }

  /**
   * @param {MouseEvent} event
   * @param {boolean} clampOutside
   */
  #resolveCoords(event, clampOutside) {
    const objectFit = getComputedStyle(this.#videoEl).objectFit || "contain";
    const contentRect = computeVideoContentRect(
      this.#videoEl.getBoundingClientRect(),
      this.#videoEl.videoWidth,
      this.#videoEl.videoHeight,
      objectFit,
    );
    return mapClientToAbsCoords(event.clientX, event.clientY, contentRect, { clampOutside });
  }

  /** @param {PointerEvent} event */
  #onPointerMove = (event) => {
    if (!this.#isEnabled()) return;

    const now = performance.now();
    const buttons = event.buttons & MOUSE_BUTTON_MASK;
    const buttonsChanged = buttons !== this.#buttons;
    if (!buttonsChanged && now - this.#lastMoveSentAt < this.#minMoveIntervalMs) {
      return;
    }

    const coords = this.#resolveCoords(event, buttons !== 0);
    if (!coords) return;

    this.#lastMoveSentAt = now;
    this.#lastX = coords.x;
    this.#lastY = coords.y;
    this.#buttons = buttons;
    this.#send(encodeAbsMouse({ buttons, x: coords.x, y: coords.y, wheel: 0 }));
  };

  /** @param {PointerEvent} event */
  #onPointerDown = (event) => {
    if (!this.#isEnabled()) return;

    // 點擊畫面時讓表單輸入框失焦，讓後續鍵盤輸入直接傳給目標主機
    if (document.activeElement instanceof HTMLElement) {
      document.activeElement.blur();
    }

    const coords = this.#resolveCoords(event, false);
    if (!coords) return;

    event.preventDefault();
    this.#videoEl.setPointerCapture?.(event.pointerId);

    this.#lastX = coords.x;
    this.#lastY = coords.y;
    this.#buttons = event.buttons & MOUSE_BUTTON_MASK;
    this.#send(encodeAbsMouse({ buttons: this.#buttons, x: coords.x, y: coords.y, wheel: 0 }));
  };

  /** @param {PointerEvent} event */
  #onPointerUp = (event) => {
    if (!this.#isEnabled()) return;

    const coords = this.#resolveCoords(event, true);
    const x = coords?.x ?? this.#lastX;
    const y = coords?.y ?? this.#lastY;
    this.#lastX = x;
    this.#lastY = y;
    this.#buttons = event.buttons & MOUSE_BUTTON_MASK;
    this.#send(encodeAbsMouse({ buttons: this.#buttons, x, y, wheel: 0 }));
  };

  /** @param {WheelEvent} event */
  #onWheel = (event) => {
    if (!this.#isEnabled()) return;
    const coords = this.#resolveCoords(event, false);
    if (!coords) return;

    const wheel = wheelDeltaToHidStep(event.deltaY);
    if (wheel === 0) return;

    event.preventDefault();
    this.#lastX = coords.x;
    this.#lastY = coords.y;
    this.#send(encodeAbsMouse({ buttons: this.#buttons, x: coords.x, y: coords.y, wheel }));
  };

  /** @param {MouseEvent} event */
  #onContextMenu = (event) => {
    if (this.#isEnabled()) {
      event.preventDefault();
    }
  };
}
