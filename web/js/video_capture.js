/**
 * 解析解析度預設字串（支援 "1920x1080" 自動最高 FPS，或 "1920x1080@60" 指定 FPS）。
 * @param {string} preset
 * @returns {{ width: number, height: number, frameRate: number | null } | null}
 */
export function parseResolutionPreset(preset) {
  if (!preset || preset === "auto") return null;
  const match = /^(\d+)x(\d+)(?:@(\d+))?$/.exec(preset);
  if (!match) return null;

  const width = Number(match[1]);
  const height = Number(match[2]);
  const frameRate = match[3] !== undefined ? Number(match[3]) : null;
  if (width <= 0 || height <= 0 || (frameRate !== null && frameRate <= 0)) return null;

  return { width, height, frameRate };
}

/**
 * 計算「真 1:1 實體像素模式」下 video 元素應設定的 CSS 尺寸，
 * 扣除 window.devicePixelRatio 以避免系統 DPI 縮放造成畫面過大。
 * @param {number} videoWidth
 * @param {number} videoHeight
 * @param {number} [devicePixelRatio=1]
 * @returns {{ width: number, height: number } | null}
 */
export function computePhysicalPixelSize(videoWidth, videoHeight, devicePixelRatio = 1) {
  if (videoWidth <= 0 || videoHeight <= 0) return null;
  const dpr = devicePixelRatio > 0 ? devicePixelRatio : 1;
  return {
    width: Math.round((videoWidth / dpr) * 100) / 100,
    height: Math.round((videoHeight / dpr) * 100) / 100,
  };
}

/**
 * 管理 USB 影像擷取裝置列舉、串流播放、縮放模式、FPS 量測與截圖。
 */
export class VideoCapture {
  /** @type {HTMLVideoElement} */
  #videoEl;
  /** @type {HTMLElement} */
  #stageEl;
  /** @type {HTMLElement} */
  #placeholderEl;
  /** @type {HTMLSelectElement} */
  #videoSelect;
  /** @type {HTMLSelectElement} */
  #audioSelect;
  /** @type {HTMLSelectElement} */
  #resolutionSelect;
  /** @type {HTMLSelectElement} */
  #scaleSelect;
  /** @type {(live: boolean, text: string) => void} */
  #onStatus;
  /** @type {(message: string | null) => void} */
  #onError;
  /** @type {(active: boolean) => void} */
  #onActiveChange;

  /** @type {MediaStream | null} */
  #stream = null;
  #lastDeviceId = "";
  #fpsFrames = 0;
  #fpsLastTime = 0;
  #measuredFps = 0;
  /** @type {number | null} */
  #vfcHandle = null;

  /**
   * @param {object} options
   * @param {HTMLVideoElement} options.videoEl
   * @param {HTMLElement} options.stageEl
   * @param {HTMLElement} options.placeholderEl
   * @param {HTMLSelectElement} options.videoSelect
   * @param {HTMLSelectElement} options.audioSelect
   * @param {HTMLSelectElement} options.resolutionSelect
   * @param {HTMLSelectElement} options.scaleSelect
   * @param {(live: boolean, text: string) => void} options.onStatus
   * @param {(message: string | null) => void} options.onError
   * @param {(active: boolean) => void} options.onActiveChange
   */
  constructor(options) {
    this.#videoEl = options.videoEl;
    this.#stageEl = options.stageEl;
    this.#placeholderEl = options.placeholderEl;
    this.#videoSelect = options.videoSelect;
    this.#audioSelect = options.audioSelect;
    this.#resolutionSelect = options.resolutionSelect;
    this.#scaleSelect = options.scaleSelect;
    this.#onStatus = options.onStatus;
    this.#onError = options.onError;
    this.#onActiveChange = options.onActiveChange;
  }

  get isActive() {
    return this.#stream !== null;
  }

  async init() {
    this.#videoEl.addEventListener("loadedmetadata", () => {
      this.applyScaleMode();
      this.#refreshLiveStats();
    });

    window.addEventListener("resize", () => {
      if (this.#scaleSelect.value === "1to1") {
        this.applyScaleMode();
      }
    });

    navigator.mediaDevices?.addEventListener("devicechange", () => {
      this.listDevices(true);
    });

    this.applyScaleMode();
    await this.listDevices(false);
  }

  async listDevices(preserveSelection = true) {
    if (!navigator.mediaDevices?.enumerateDevices) {
      this.#onError("目前環境不支援 MediaDevices API。請使用 Chrome / Edge 並透過 localhost 開啟。");
      return;
    }

    const prevVideo = preserveSelection ? this.#videoSelect.value : "";
    const prevAudio = preserveSelection ? this.#audioSelect.value : "none";

    const devices = await navigator.mediaDevices.enumerateDevices();
    const videoInputs = devices.filter((d) => d.kind === "videoinput");
    const audioInputs = devices.filter((d) => d.kind === "audioinput");

    this.#populateVideoSelect(videoInputs, prevVideo);
    this.#populateAudioSelect(audioInputs, prevAudio);
  }

  async start() {
    this.#onError(null);
    const wasActive = this.isActive;
    this.stop();

    // Windows USB 擷取卡（如 MS2109 534d:2109）剛停止串流後需要短暫時間釋放裝置
    if (wasActive) {
      await new Promise((resolve) => setTimeout(resolve, 180));
    }

    const videoConstraintAttempts = this.#buildVideoConstraintAttempts();
    const audioId = this.#audioSelect.value;
    const audioConstraints =
      audioId && audioId !== "none"
        ? {
            deviceId: { exact: audioId },
            echoCancellation: false,
            noiseSuppression: false,
            autoGainControl: false,
          }
        : false;

    try {
      this.#onStatus(false, "啟動中...");
      this.#stream = await this.#openStreamWithFallback(videoConstraintAttempts, audioConstraints);

      this.#videoEl.srcObject = this.#stream;
      this.#videoEl.muted = !audioConstraints;
      await this.#videoEl.play();

      this.#placeholderEl.style.display = "none";
      this.#onActiveChange(true);

      // 授權成功後重新列出裝置，讓下拉選單顯示完整名稱
      await this.listDevices(true);

      const activeVideoId = this.#stream.getVideoTracks()[0]?.getSettings()?.deviceId;
      if (activeVideoId) {
        if (this.#lastDeviceId && this.#lastDeviceId !== activeVideoId) {
          this.#resetResolutionOptionLabels();
        }
        this.#lastDeviceId = activeVideoId;
        this.#videoSelect.value = activeVideoId;
      }

      this.#updateDetectedFpsLabel();
      this.applyScaleMode();
      this.#refreshLiveStats();
      this.#startFpsMonitor();
    } catch (err) {
      console.error(err);
      this.stop();
      const message = err instanceof Error ? `${err.name} - ${err.message}` : String(err);
      this.#onError(`無法啟動影像裝置：${message}`);
    }
  }

  stop() {
    if (this.#vfcHandle !== null && "cancelVideoFrameCallback" in this.#videoEl) {
      this.#videoEl.cancelVideoFrameCallback(this.#vfcHandle);
      this.#vfcHandle = null;
    }
    if (this.#stream) {
      for (const track of this.#stream.getTracks()) {
        track.stop();
      }
      this.#stream = null;
    }

    this.#videoEl.srcObject = null;
    this.#placeholderEl.style.display = "flex";
    this.#onActiveChange(false);
    this.#onStatus(false, "已停止");
  }

  applyScaleMode() {
    const mode = this.#scaleSelect.value;
    const isPhysicalOneToOne = mode === "1to1";
    const isCssOneToOne = mode === "1to1-css";
    const isOneToOne = isPhysicalOneToOne || isCssOneToOne;

    this.#videoEl.classList.toggle("sharp", mode === "fit-sharp" || isOneToOne);
    this.#stageEl.classList.toggle("pixel-1to1", isOneToOne);

    if (isPhysicalOneToOne) {
      const size = computePhysicalPixelSize(
        this.#videoEl.videoWidth,
        this.#videoEl.videoHeight,
        window.devicePixelRatio,
      );
      if (size) {
        this.#videoEl.style.width = `${size.width}px`;
        this.#videoEl.style.height = `${size.height}px`;
      }
    } else if (isCssOneToOne && this.#videoEl.videoWidth && this.#videoEl.videoHeight) {
      this.#videoEl.style.width = `${this.#videoEl.videoWidth}px`;
      this.#videoEl.style.height = `${this.#videoEl.videoHeight}px`;
    } else {
      this.#videoEl.style.width = "";
      this.#videoEl.style.height = "";
    }
  }

  takeSnapshot() {
    if (!this.#stream || !this.#videoEl.videoWidth) return;

    const canvas = document.createElement("canvas");
    canvas.width = this.#videoEl.videoWidth;
    canvas.height = this.#videoEl.videoHeight;
    canvas.getContext("2d")?.drawImage(this.#videoEl, 0, 0);

    const link = document.createElement("a");
    link.download = `kvm-snapshot-${Date.now()}.png`;
    link.href = canvas.toDataURL("image/png");
    link.click();
  }

  toggleFullscreen() {
    if (!document.fullscreenElement) {
      this.#stageEl.requestFullscreen?.();
    } else {
      document.exitFullscreen?.();
    }
  }

  /** @param {MediaDeviceInfo[]} videoInputs @param {string} prevVideo */
  #populateVideoSelect(videoInputs, prevVideo) {
    this.#videoSelect.innerHTML = "";
    if (videoInputs.length === 0) {
      const opt = document.createElement("option");
      opt.value = "";
      opt.textContent = "找不到影像裝置";
      this.#videoSelect.appendChild(opt);
      return;
    }

    videoInputs.forEach((device, idx) => {
      const opt = document.createElement("option");
      opt.value = device.deviceId;
      opt.textContent = device.label || `影像裝置 #${idx + 1}（授權後顯示名稱）`;
      this.#videoSelect.appendChild(opt);
    });

    if (prevVideo && videoInputs.some((d) => d.deviceId === prevVideo)) {
      this.#videoSelect.value = prevVideo;
    }
  }

  /** @param {MediaDeviceInfo[]} audioInputs @param {string} prevAudio */
  #populateAudioSelect(audioInputs, prevAudio) {
    this.#audioSelect.innerHTML = '<option value="none">不擷取音訊</option>';

    audioInputs.forEach((device, idx) => {
      const opt = document.createElement("option");
      opt.value = device.deviceId;
      opt.textContent = device.label || `音訊裝置 #${idx + 1}`;
      this.#audioSelect.appendChild(opt);
    });

    if (prevAudio && (prevAudio === "none" || audioInputs.some((d) => d.deviceId === prevAudio))) {
      this.#audioSelect.value = prevAudio;
    }
  }

  /**
   * 依序嘗試由嚴格到寬鬆的影像條件開啟串流：
   * 優先鎖定目標解析度並請求最高 FPS，若裝置不支援則逐步放寬。
   * @param {MediaTrackConstraints[]} attempts
   * @param {MediaTrackConstraints | boolean} audioConstraints
   */
  async #openStreamWithFallback(attempts, audioConstraints) {
    let lastError = null;
    for (const videoConstraints of attempts) {
      try {
        return await navigator.mediaDevices.getUserMedia({
          video: videoConstraints,
          audio: audioConstraints,
        });
      } catch (err) {
        lastError = err;
      }
    }
    throw lastError;
  }

  /** @returns {MediaTrackConstraints[]} */
  #buildVideoConstraintAttempts() {
    /** @type {MediaTrackConstraints} */
    const base = {};
    if (this.#videoSelect.value) {
      base.deviceId = { exact: this.#videoSelect.value };
    }

    const parsed = parseResolutionPreset(this.#resolutionSelect.value);
    if (!parsed) {
      return [base];
    }

    const targetFps = parsed.frameRate ?? 60;
    return [
      {
        ...base,
        width: { exact: parsed.width },
        height: { exact: parsed.height },
        frameRate: { ideal: targetFps },
      },
      {
        ...base,
        width: { exact: parsed.width },
        height: { exact: parsed.height },
      },
      {
        ...base,
        width: { ideal: parsed.width },
        height: { ideal: parsed.height },
      },
    ];
  }

  #resetResolutionOptionLabels() {
    for (const opt of this.#resolutionSelect.options) {
      const baseLabel = opt.dataset.label;
      if (baseLabel) {
        opt.textContent = `${baseLabel}（最高 FPS）`;
      }
    }
  }

  #updateDetectedFpsLabel() {
    const selectedOpt = this.#resolutionSelect.selectedOptions[0];
    const baseLabel = selectedOpt?.dataset?.label;
    if (!baseLabel || !this.#stream) return;

    const settings = this.#stream.getVideoTracks()[0]?.getSettings();
    const parsed = parseResolutionPreset(selectedOpt.value);
    if (!settings?.frameRate || !parsed) return;

    if (settings.width === parsed.width && settings.height === parsed.height) {
      selectedOpt.textContent = `${baseLabel}（${Math.round(settings.frameRate)} fps）`;
    }
  }

  #startFpsMonitor() {
    this.#fpsFrames = 0;
    this.#fpsLastTime = performance.now();
    this.#measuredFps = 0;

    if (!("requestVideoFrameCallback" in this.#videoEl)) return;

    const onFrame = (now) => {
      if (!this.#stream) return;
      this.#fpsFrames += 1;
      const elapsed = now - this.#fpsLastTime;
      if (elapsed >= 1000) {
        this.#measuredFps = Math.round((this.#fpsFrames * 1000) / elapsed);
        this.#fpsFrames = 0;
        this.#fpsLastTime = now;
        this.#refreshLiveStats();
      }
      this.#vfcHandle = this.#videoEl.requestVideoFrameCallback(onFrame);
    };

    this.#vfcHandle = this.#videoEl.requestVideoFrameCallback(onFrame);
  }

  #refreshLiveStats() {
    if (!this.#stream) return;
    const track = this.#stream.getVideoTracks()[0];
    const settings = track?.getSettings() ?? {};
    const caps = track?.getCapabilities?.() ?? null;
    const w = this.#videoEl.videoWidth || settings.width || "?";
    const h = this.#videoEl.videoHeight || settings.height || "?";
    const fps = this.#measuredFps || (settings.frameRate ? Math.round(settings.frameRate) : "?");
    const maxInfo =
      caps?.width?.max && caps?.height?.max
        ? `（上限 ${caps.width.max}×${caps.height.max}）`
        : "";
    this.#onStatus(true, `${w}×${h} @ ${fps} fps${maxInfo}`);
  }
}
