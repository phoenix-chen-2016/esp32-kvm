import { describe, it } from "node:test";
import assert from "node:assert/strict";
import {
  computeVideoContentRect,
  mapClientToAbsCoords,
  wheelDeltaToHidStep,
} from "../js/input_mouse.js";
import { ABS_MOUSE_MAX } from "../js/protocol.js";

describe("computeVideoContentRect", () => {
  it("subtracts pillarbox (left/right) black bars for wide containers", () => {
    // Container 2000x900, Video 16:9 (1920x1080) -> fitted width = 1600, left offset = 200
    const rect = computeVideoContentRect(
      { left: 10, top: 50, width: 2000, height: 900 },
      1920,
      1080,
      "contain",
    );
    assert.deepEqual(rect, { left: 210, top: 50, width: 1600, height: 900 });
  });

  it("subtracts letterbox (top/bottom) black bars for tall containers", () => {
    // Container 1600x1200, Video 16:9 (1920x1080) -> fitted height = 900, top offset = 150
    const rect = computeVideoContentRect(
      { left: 0, top: 40, width: 1600, height: 1200 },
      1920,
      1080,
      "contain",
    );
    assert.deepEqual(rect, { left: 0, top: 190, width: 1600, height: 900 });
  });

  it("uses full element rect when object-fit is fill (1:1 mode)", () => {
    const elem = { left: 12, top: 34, width: 1536, height: 864 };
    assert.deepEqual(computeVideoContentRect(elem, 1920, 1080, "fill"), elem);
  });
});

describe("mapClientToAbsCoords", () => {
  const contentRect = { left: 100, top: 50, width: 1000, height: 500 };

  it("maps corners and center to 0..32767", () => {
    assert.deepEqual(mapClientToAbsCoords(100, 50, contentRect), { x: 0, y: 0 });
    assert.deepEqual(mapClientToAbsCoords(1100, 550, contentRect), {
      x: ABS_MOUSE_MAX,
      y: ABS_MOUSE_MAX,
    });
    assert.deepEqual(mapClientToAbsCoords(600, 300, contentRect), {
      x: Math.round(ABS_MOUSE_MAX / 2),
      y: Math.round(ABS_MOUSE_MAX / 2),
    });
  });

  it("ignores points inside black bars by default, clamps when dragging", () => {
    assert.equal(mapClientToAbsCoords(50, 300, contentRect), null);
    assert.deepEqual(
      mapClientToAbsCoords(50, 600, contentRect, { clampOutside: true }),
      { x: 0, y: ABS_MOUSE_MAX },
    );
  });
});

describe("wheelDeltaToHidStep", () => {
  it("converts browser wheel deltaY to HID scroll direction", () => {
    assert.equal(wheelDeltaToHidStep(-100), 1);
    assert.equal(wheelDeltaToHidStep(100), -1);
    assert.equal(wheelDeltaToHidStep(0), 0);
  });
});
