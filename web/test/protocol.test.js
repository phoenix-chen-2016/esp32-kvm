import { describe, it } from "node:test";
import assert from "node:assert/strict";
import { hmacSha256 } from "../js/crypto.js";
import {
  ABS_MOUSE_MAX,
  AuthStatus,
  PacketType,
  decodeAuthChallenge,
  decodeAuthResult,
  decodePong,
  encodeAbsMouse,
  encodeAuthResponse,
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

  it("computes RFC 4231 HMAC-SHA256 Test Case 2", () => {
    const digest = hmacSha256("Jefe", new TextEncoder().encode("what do ya want for nothing?"));
    const hex = [...digest].map((b) => b.toString(16).padStart(2, "0")).join("");
    assert.equal(hex, "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843");
  });

  it("encodes and decodes auth challenge, response, and result packets", () => {
    const nonce = new Uint8Array(16).map((_, i) => i + 1);
    const challengePkt = new Uint8Array(17);
    challengePkt[0] = PacketType.AUTH_CHALLENGE;
    challengePkt.set(nonce, 1);

    assert.deepEqual(decodeAuthChallenge(challengePkt), nonce);
    assert.equal(decodeAuthChallenge(new Uint8Array([PacketType.AUTH_CHALLENGE, 1, 2])), null);

    const digest = hmacSha256("esp32kvm123", nonce);
    const resp = encodeAuthResponse(digest);
    assert.equal(resp.byteLength, 33);
    assert.equal(resp[0], PacketType.AUTH_RESPONSE);
    assert.deepEqual(resp.slice(1), digest);

    assert.equal(
      decodeAuthResult(new Uint8Array([PacketType.AUTH_RESULT, AuthStatus.OK])),
      AuthStatus.OK,
    );
    assert.equal(
      decodeAuthResult(new Uint8Array([PacketType.AUTH_RESULT, AuthStatus.SUPERSEDED])),
      AuthStatus.SUPERSEDED,
    );
    assert.equal(decodeAuthResult(new Uint8Array([PacketType.PING, 0])), null);
  });
});
