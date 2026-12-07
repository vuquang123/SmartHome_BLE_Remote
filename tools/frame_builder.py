#!/usr/bin/env python3
"""
CLI Frame Builder & Decoder for:
  1. BLE Manufacturer Specific Data (nRF Connect Advertiser)
  2. ADI Figure 13 UART Frame Protocol:
     [0xAB] [0xCD] [CMD] [DL] [DATA...] [0xE1] [0xE2] [CRC16_H] [CRC16_L]
"""

import argparse
import sys
from typing import List, Tuple

FRAME_H1 = 0xAB
FRAME_H2 = 0xCD
FRAME_T1 = 0xE1
FRAME_T2 = 0xE2

CMD_NAMES = {
    0x01: "SET_RELAY",
    0x02: "SET_PWM",
    0x03: "SET_SERVO",
    0x04: "ALL_OFF",
    0x05: "GET_STATUS",
    0x80: "ACK",
    0x81: "NACK",
}


def crc16_ccitt_false(data: bytes) -> int:
    crc = 0xFFFF
    for b in data:
        crc ^= (b << 8)
        for _ in range(8):
            if crc & 0x8000:
                crc = ((crc << 1) ^ 0x1021) & 0xFFFF
            else:
                crc = (crc << 1) & 0xFFFF
    return crc


def build_uart_frame(cmd: int, data: bytes) -> bytes:
    if len(data) > 32:
        raise ValueError("Data length exceeds maximum 32 bytes")
    body = bytes([FRAME_H1, FRAME_H2, cmd & 0xFF, len(data)]) + data + bytes([FRAME_T1, FRAME_T2])
    crc = crc16_ccitt_false(body)
    return body + bytes([(crc >> 8) & 0xFF, crc & 0xFF])


def build_ble_mfg_data(seq: int, cmd: int, params: bytes) -> bytes:
    # Payload after Company ID 0xFFFF: ['S', 'H', SEQ, CMD, PARAM_LEN, PARAMS...]
    return bytes([0x53, 0x48, seq & 0xFF, cmd & 0xFF, len(params)]) + params


def decode_uart_frame(raw: bytes) -> Tuple[int, bytes, int, int, bool]:
    if len(raw) < 8:
        raise ValueError(f"Frame too short ({len(raw)} bytes, min 8)")
    if raw[0] != FRAME_H1 or raw[1] != FRAME_H2:
        raise ValueError(f"Invalid header: {raw[0]:02X} {raw[1]:02X}")
    cmd = raw[2]
    dl = raw[3]
    expected_len = 8 + dl
    if len(raw) != expected_len:
        raise ValueError(f"Length mismatch: expected {expected_len} bytes for DL={dl}, got {len(raw)}")
    payload = raw[4:4 + dl]
    t1, t2 = raw[4 + dl], raw[5 + dl]
    if t1 != FRAME_T1 or t2 != FRAME_T2:
        raise ValueError(f"Invalid trailer: {t1:02X} {t2:02X}")
    rx_crc = (raw[6 + dl] << 8) | raw[7 + dl]
    calc_crc = crc16_ccitt_false(raw[:6 + dl])
    return cmd, payload, rx_crc, calc_crc, (rx_crc == calc_crc)


def parse_hex_bytes(tokens: List[str]) -> bytes:
    joined = " ".join(tokens).replace(",", " ").replace("0x", "").replace("0X", "")
    parts = [p for p in joined.split() if p]
    if len(parts) == 1 and len(parts[0]) > 2:
        return bytes.fromhex(parts[0])
    return bytes(int(p, 16) for p in parts)


def run_self_test() -> int:
    # Vector 1: CRC-16/CCITT-FALSE standard check on b"123456789" -> 0x29B1
    assert crc16_ccitt_false(b"123456789") == 0x29B1

    # Vector 2: SET_RELAY seq=1, relay=1, state=1
    frame = build_uart_frame(0x01, bytes([0x01, 0x01, 0x01]))
    assert frame[:4] == bytes([0xAB, 0xCD, 0x01, 0x03])
    assert frame[7:9] == bytes([0xE1, 0xE2])
    cmd, payload, rx_crc, calc_crc, ok = decode_uart_frame(frame)
    assert ok and cmd == 0x01 and payload == bytes([0x01, 0x01, 0x01]) and rx_crc == calc_crc

    # Vector 3: BLE Manufacturer Data for nRF Connect (Company ID 0xFFFF)
    ble = build_ble_mfg_data(1, 0x01, bytes([0x01, 0x01]))
    assert ble == bytes([0x53, 0x48, 0x01, 0x01, 0x02, 0x01, 0x01])

    # Vector 4: Corrupt bit check
    bad = bytearray(frame)
    bad[5] ^= 0x01
    _, _, _, _, ok_bad = decode_uart_frame(bytes(bad))
    assert not ok_bad

    print("frame_builder.py self-test PASSED (CRC16=0x29B1, UART Frame & BLE Mfg vectors verified)")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="BLE & ADI Fig.13 UART Frame Builder")
    parser.add_argument("--ble", action="store_true", help="Output nRF Connect BLE Manufacturer Data")
    parser.add_argument("--uart", action="store_true", help="Output ADI Fig.13 UART Frame bytes")
    parser.add_argument("--seq", type=lambda x: int(x, 0), default=1, help="Sequence ID (0..255)")
    parser.add_argument("--cmd", type=lambda x: int(x, 0), default=0x01, help="Command ID (e.g. 0x01)")
    parser.add_argument("--params", nargs="*", default=[], help="Hex parameter bytes (e.g. 01 01)")
    parser.add_argument("--decode", nargs="+", help="Decode an ADI Fig.13 UART hex frame")
    parser.add_argument("--self-test", action="store_true", help="Run built-in test vectors")
    args = parser.parse_args()

    if args.self_test:
        return run_self_test()

    if args.decode:
        raw = parse_hex_bytes(args.decode)
        cmd, payload, rx_crc, calc_crc, ok = decode_uart_frame(raw)
        print(f"CMD=0x{cmd:02X} ({CMD_NAMES.get(cmd, 'UNKNOWN')}) DL={len(payload)} "
              f"DATA={payload.hex(' ').upper()} CRC_RX=0x{rx_crc:04X} CRC_CALC=0x{calc_crc:04X} OK={ok}")
        return 0 if ok else 1

    params = parse_hex_bytes(args.params) if args.params else b""
    if not args.ble and not args.uart:
        args.ble = True
        args.uart = True

    if args.ble:
        ble = build_ble_mfg_data(args.seq, args.cmd, params)
        print(f"nRF Connect Company ID : 0xFFFF")
        print(f"nRF Connect Data (Hex) : {ble.hex(' ').upper()}")

    if args.uart:
        uart_data = bytes([args.seq & 0xFF]) + params
        frame = build_uart_frame(args.cmd, uart_data)
        print(f"ADI Fig.13 UART Frame  : {frame.hex(' ').upper()}")

    return 0


if __name__ == "__main__":
    sys.exit(main())
