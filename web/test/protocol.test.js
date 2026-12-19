import { describe, it } from "node:test";
import assert from "node:assert/strict";
import {
  ABS_MOUSE_MAX,
  PacketType,
  decodePong,
  encodeAbsMouse,
  encodeKeyboard,
  encodePing,
  encodeReleaseAll,
} from "../js/protocol.js";

describe("protocol encoding", () => {
  it("encodes absolute mouse packet in Little-Endian with signed wheel", () => {
    const bytes = encodeAbsMouse({ buttons: 0xff, x: 0x1234, y: ABS_MOUSE_MAX, wheel: -3 });
    assert.deepEqual([...bytes], [PacketType.ABS_MOUSE, 0x07, 0x34, 0x12, 0xff, 0x7f, 0xfd]);
  });

  it("clamps out-of-range mouse coordinates and wheel values", () => {
    const bytes = encodeAbsMouse({ buttons: 0x01, x: -50, y: 99999, wheel: 500 });
    assert.deepEqual([...bytes], [PacketType.ABS_MOUSE, 0x01, 0x00, 0x00, 0xff, 0x7f, 0x7f]);
  });

  it("encodes 6-KRO keyboard report and truncates extra keys", () => {
    const bytes = encodeKeyboard(0x05, [0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0a]);
    assert.deepEqual(
      [...bytes],
      [PacketType.KEYBOARD, 0x05, 0x00, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09],
    );
  });

  it("encodes release all packet", () => {
    assert.deepEqual([...encodeReleaseAll()], [PacketType.RELEASE_ALL]);
  });

  it("round-trips ping and pong timestamps", () => {
    const ping = encodePing(123456);
    assert.equal(ping.byteLength, 5);
    assert.equal(ping[0], PacketType.PING);
    assert.equal(decodePong(ping), 123456);
    assert.equal(decodePong(new Uint8Array([0x01, 0, 0, 0, 0])), null);
    assert.equal(decodePong(new Uint8Array([0x04, 1, 2])), null);
  });
});
