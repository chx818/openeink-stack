"""Send one bounded test image to the specifically flashed XL3N over BLE."""

import argparse
import asyncio
import json
from pathlib import Path
import sys
import time

sys.path.insert(0, str(Path(__file__).resolve().parent / "target-firmware/python-deps"))
from bleak import BleakClient, BleakScanner
from make_xl3n_test_macros import SERVICE, CHAR, planes
from project_paths import PROJECT_ROOT


async def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--panel", choices=("4in2", "2in13"), default="4in2")
    parser.add_argument("--mode", choices=("inspect", "test", "red", "white", "black"), default="inspect")
    identity_path = PROJECT_ROOT / "device-identity.json"
    identity = json.loads(identity_path.read_text(encoding="utf-8")) if identity_path.exists() else {}
    parser.add_argument("--address", default=identity.get("ble_address"), help="target address; defaults to device-identity.json")
    args = parser.parse_args()
    if not args.address:
        parser.error("provide --address or device-identity.json")
    device = await BleakScanner.find_device_by_filter(
        lambda dev, adv: dev.address.upper() == args.address.upper()
        and adv.local_name == "Ihopeseral_uarttrans", timeout=20)
    if device is None:
        raise RuntimeError("XL3N not advertising; disconnect other BLE clients first")
    notifications = asyncio.Queue()
    started = time.monotonic()
    responses = []

    def notify(sender, data):
        notifications.put_nowait(bytes(data))

    async with BleakClient(device, timeout=30) as client:
        print("Connected", client.address, "MTU", client.mtu_size, flush=True)
        for service in client.services:
            print("service", service.uuid, flush=True)
            for characteristic in service.characteristics:
                print(" characteristic", characteristic.uuid, characteristic.properties, flush=True)
        characteristic = client.services.get_characteristic(CHAR)
        if characteristic is None or characteristic.service_uuid != SERVICE:
            raise RuntimeError("Expected EPD GATT service/characteristic not present")
        if args.mode == "inspect":
            return
        await client.start_notify(characteristic, notify)
        response_write = "write" in characteristic.properties
        payload_limit = min(200, client.mtu_size - 4)
        if not response_write:
            payload_limit = min(payload_limit, characteristic.max_write_without_response_size - 1)
        if payload_limit < 1:
            raise RuntimeError("Invalid negotiated packet size")
        print("Data bytes/packet", payload_limit, "write response", response_write, flush=True)

        async def command(data, timeout=12):
            if not notifications.empty():
                raise RuntimeError("Unexpected pending notification; stop instead of losing protocol alignment")
            await client.write_gatt_char(characteristic, data, response=response_write)
            ack = await asyncio.wait_for(notifications.get(), timeout)
            responses.append([data[0], ack.hex()])
            if len(ack) != 2 or ack[0] != data[0] or ack[1] != 0:
                raise RuntimeError(f"EPD command {data[0]:02x} failed/misaligned: {ack.hex()}")
            return ack

        if args.mode in ("white", "black"):
            ack = await command(bytes([1, 255 if args.mode == "white" else 0]), timeout=60)
            print("Clear-screen firmware reply", ack.hex(), flush=True)
        else:
            print("Initialize BWR", (await command(b"\x00\x02", timeout=30)).hex(), flush=True)
            if args.panel == "2in13":
                from m3_image import test_planes
                frame_planes = (bytes(2756), bytes([255])*2756) if args.mode == "red" else test_planes()
            else:
                frame_planes = planes(args.mode)
            for opcode, data, label in zip((4, 5), frame_planes, ("BW", "RED")):
                await command(bytes([opcode]))
                for offset in range(0, len(data), payload_limit):
                    await command(b"\x02" + data[offset:offset + payload_limit])
                    if offset % (payload_limit * 25) == 0:
                        print(f"{label} {min(offset+payload_limit,len(data))}/{len(data)}; {time.monotonic()-started:.1f}s", flush=True)
                print(label, "complete", flush=True)
            print("Triggering one refresh", flush=True)
            ack = await command(b"\x03", timeout=90)
            print("Refresh firmware reply", ack.hex(), flush=True)
        await client.stop_notify(characteristic)
        print("Firmware reports command complete; physical image must be observed", flush=True)
    report = {"panel": args.panel, "address": args.address, "mode": args.mode, "elapsed_seconds": time.monotonic()-started,
              "command_count": len(responses), "responses": responses,
              "physical_image_confirmed": False}
    (PROJECT_ROOT / f"target-firmware/phone-tests/ble-{args.panel}-{args.mode}-result.json").write_text(json.dumps(report, indent=2))


if __name__ == "__main__":
    asyncio.run(main())
