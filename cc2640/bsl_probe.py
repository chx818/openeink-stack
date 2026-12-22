"""CC26xx/CC13xx ROM serial-bootloader probe over the CherryDAP USB2UART CDC.

Two things matter here and both are easy to get wrong:

1. Entering the ROM bootloader requires the CCFG "bootloader backdoor" DIO to be
   held at its active level *during reset*. Just resetting the tag is not enough.
2. The host normally has to send the sync sequence 0x55 0x55; the device answers
   0x00 0x00 (ACK) or 0xCC (NAK). Passive listening alone can wait forever.

Usage:
    python bsl_probe.py [port] [--baud 115200] [--seconds 5]
"""
import argparse
import sys
import time

import serial

SYNC = b"\x55\x55"
ACK = b"\x00\x00"


def hexdump(data: bytes) -> str:
    return " ".join(f"{b:02X}" for b in data)


def listen(port: serial.Serial, seconds: float) -> bytes:
    deadline = time.time() + seconds
    buf = b""
    while time.time() < deadline:
        chunk = port.read(port.in_waiting or 1)
        if chunk:
            buf += chunk
    return buf


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("port", nargs="?", default="COM15")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--seconds", type=float, default=4.0)
    args = ap.parse_args()

    try:
        ser = serial.Serial(args.port, args.baud, timeout=0.2, write_timeout=1.0)
    except serial.SerialException as exc:
        print(f"cannot open {args.port}: {exc}")
        return 2

    print(f"open {args.port} @ {args.baud}")
    ser.reset_input_buffer()

    print(f"[1] passive listen for {args.seconds:.0f}s ...")
    data = listen(ser, args.seconds)
    if data:
        print(f"    got {len(data)} bytes: {hexdump(data[:64])}")
    else:
        print("    nothing (expected unless the tag is already in BSL mode)")

    print("[2] sending sync 0x55 0x55 (up to 10 times) ...")
    got_ack = False
    for attempt in range(1, 11):
        ser.reset_input_buffer()
        ser.write(SYNC)
        ser.flush()
        resp = listen(ser, 0.4)
        if resp:
            print(f"    #{attempt}: response {hexdump(resp[:64])}")
            if resp[:2] == ACK:
                got_ack = True
                print("    -> ACK: ROM bootloader is answering!")
                break
            if resp[:1] == b"\xcc":
                print("    -> NAK: bootloader is there but rejected the sync")
                break
        elif attempt % 3 == 0:
            print(f"    #{attempt}: no response")

    if not got_ack:
        print("[3] result: no BSL sync answer")
        print("    checklist:")
        print("      - tag TXD -> GPIO5 (probe RX), tag RXD -> GPIO4 (probe TX), GND common")
        print("      - bootloader backdoor pin held active DURING reset, then released")
        print("      - if no backdoor pin is configured in CCFG, the ROM BSL is unreachable")
        print("    loopback sanity check (do this first if unsure):")
        print("      short GPIO4 to GPIO5, re-run, sync bytes should echo back")
        return 1

    print("[3] result: ROM bootloader reachable - flashing over UART is viable")
    return 0


if __name__ == "__main__":
    sys.exit(main())
