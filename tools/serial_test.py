"""Send one diagnostic command without intentionally resetting the ESP32."""
import argparse
from pathlib import Path
import time

import serial


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("command", choices=["c", "d", "i", "p", "v", "s", "b", "w", "t", "r", "z", "?"])
    parser.add_argument("--port", default="COM6")
    parser.add_argument("--timeout", type=float, default=55)
    parser.add_argument("--log", type=Path)
    args = parser.parse_args()
    connection = serial.Serial()
    connection.port = args.port
    connection.baudrate = 115200
    connection.timeout = 0.1
    connection.dtr = False
    connection.rts = False
    received = bytearray()
    complete = False
    failed = False
    try:
        connection.open()
        time.sleep(0.2)
        connection.reset_input_buffer()
        connection.write(args.command.encode("ascii"))
        deadline = time.monotonic() + args.timeout
        while time.monotonic() < deadline:
            chunk = connection.read(4096)
            if not chunk:
                continue
            received.extend(chunk)
            print(chunk.decode("utf-8", "replace"), end="", flush=True)
            failed |= b"[FAIL" in received or b"[ABORT]" in received
            markers = {
                "c": b"=== CONNECTION TEST DONE ===",
                "d": b"=== DIAG DONE; analog OFF ===",
                "i": b"=== ISOLATION DONE ===",
                "p": b"=== POWER CASES DONE ===",
                "v": b"=== REFERENCE POWER DONE ===",
                "s": b"=== STRICT POWER DONE ===",
                "b": b"=== B72 TEST DONE;",
                "w": b"=== WAVESHARE V2 DONE;",
                "t": b"[DONE] Refresh sequencer finished;",
                "r": b"[RESET]",
                "z": b"[RELEASED]",
                "?": b"[EXPERIMENTS]",
            }
            complete = markers[args.command] in received
            # Multi-case experiments must finish all cases before returning.
            # Other aborts finish by releasing every signal pin.
            aborted = b"[ABORT]" in received and b"[RELEASED]" in received
            if complete or (args.command not in ("i", "p") and aborted):
                break
    finally:
        connection.close()
        if args.log:
            args.log.parent.mkdir(parents=True, exist_ok=True)
            args.log.write_bytes(received)
    if not complete or failed:
        raise SystemExit(1)


if __name__ == "__main__":
    main()
