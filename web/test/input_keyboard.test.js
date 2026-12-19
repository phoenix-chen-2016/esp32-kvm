import { describe, it } from "node:test";
import assert from "node:assert/strict";
import { CODE_TO_HID_USAGE, ModifierBit, asciiToHidKey } from "../js/hid_keymap.js";
import { KeyboardState } from "../js/input_keyboard.js";

describe("KeyboardState (6-KRO)", () => {
  it("tracks modifiers and normal keys without duplicating repeated keyDown", () => {
    const kb = new KeyboardState();

    assert.equal(kb.keyDown("ControlLeft"), true);
    assert.equal(kb.keyDown("ControlLeft"), false); // repeat ignored
    assert.equal(kb.keyDown("KeyC"), true);
    assert.equal(kb.keyDown("KeyC"), false);

    assert.deepEqual(kb.getReport(), {
      modifiers: ModifierBit.LEFT_CTRL,
      keys: [CODE_TO_HID_USAGE.KeyC],
    });

    assert.equal(kb.keyUp("KeyC"), true);
    assert.equal(kb.keyUp("ControlLeft"), true);
    assert.equal(kb.isEmpty, true);
  });

  it("enforces 6-key rollover limit and ignores unknown codes", () => {
    const kb = new KeyboardState();
    const codes = ["KeyA", "KeyB", "KeyC", "KeyD", "KeyE", "KeyF"];
    for (const code of codes) {
      assert.equal(kb.keyDown(code), true);
    }
    assert.equal(kb.keyDown("KeyG"), false); // 7th key ignored
    assert.equal(kb.keyDown("UnknownKey"), false);
    assert.equal(kb.getReport().keys.length, 6);
  });

  it("clears all keys on reset()", () => {
    const kb = new KeyboardState();
    kb.keyDown("ShiftLeft");
    kb.keyDown("KeyA");
    assert.equal(kb.reset(), true);
    assert.equal(kb.reset(), false);
    assert.deepEqual(kb.getReport(), { modifiers: 0, keys: [] });
  });
});

describe("asciiToHidKey", () => {
  it("maps lowercase, uppercase, digits, and symbols", () => {
    assert.deepEqual(asciiToHidKey("a"), { modifiers: 0, usage: 0x04 });
    assert.deepEqual(asciiToHidKey("Z"), { modifiers: ModifierBit.LEFT_SHIFT, usage: 0x1d });
    assert.deepEqual(asciiToHidKey("0"), { modifiers: 0, usage: 0x27 });
    assert.deepEqual(asciiToHidKey("@"), { modifiers: ModifierBit.LEFT_SHIFT, usage: 0x1f });
    assert.deepEqual(asciiToHidKey("\n"), { modifiers: 0, usage: 0x28 });
    assert.equal(asciiToHidKey("中"), null);
  });
});
