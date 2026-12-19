import { describe, it } from "node:test";
import assert from "node:assert/strict";
import { parseResolutionPreset, computePhysicalPixelSize } from "../js/video_capture.js";

describe("parseResolutionPreset", () => {
  it("parses WxH presets with automatic max frameRate (null)", () => {
    assert.deepEqual(parseResolutionPreset("1920x1080"), {
      width: 1920,
      height: 1080,
      frameRate: null,
    });
    assert.deepEqual(parseResolutionPreset("1280x720"), {
      width: 1280,
      height: 720,
      frameRate: null,
    });
  });

  it("parses valid WxH@FPS presets", () => {
    assert.deepEqual(parseResolutionPreset("1920x1080@60"), {
      width: 1920,
      height: 1080,
      frameRate: 60,
    });
    assert.deepEqual(parseResolutionPreset("1280x720@30"), {
      width: 1280,
      height: 720,
      frameRate: 30,
    });
  });

  it("returns null for auto or invalid values", () => {
    assert.equal(parseResolutionPreset("auto"), null);
    assert.equal(parseResolutionPreset(""), null);
    assert.equal(parseResolutionPreset("1920x1080@"), null);
    assert.equal(parseResolutionPreset("0x1080@60"), null);
    assert.equal(parseResolutionPreset("1920x1080@0"), null);
  });
});

describe("computePhysicalPixelSize", () => {
  it("divides video dimensions by devicePixelRatio for true 1:1 physical pixels", () => {
    assert.deepEqual(computePhysicalPixelSize(1920, 1080, 1), {
      width: 1920,
      height: 1080,
    });
    assert.deepEqual(computePhysicalPixelSize(1920, 1080, 1.25), {
      width: 1536,
      height: 864,
    });
    assert.deepEqual(computePhysicalPixelSize(1920, 1080, 1.5), {
      width: 1280,
      height: 720,
    });
  });

  it("returns null for non-positive dimensions and falls back to dpr=1 when invalid", () => {
    assert.equal(computePhysicalPixelSize(0, 1080, 1.5), null);
    assert.equal(computePhysicalPixelSize(1920, 0, 1.5), null);
    assert.deepEqual(computePhysicalPixelSize(1920, 1080, 0), {
      width: 1920,
      height: 1080,
    });
  });
});
