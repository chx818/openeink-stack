"""Program and verify checked release or source-built CC2640R2F firmware.

Uses TI's BSD-licensed CC26x0 SRAM flash loader distributed with OpenOCD.
The original firmware has already been erased with the user's authorization.
This script checks the image, loader, target ID, and RAM readback before Flash.
"""

import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import time
import usb.core

from project_paths import PROJECT_ROOT
from cjtag_diagnose import Probe
from cjtag_target import Tap, RawDap, TRANSITIONS


IMAGE_SHA = "1b93c4f5230c5ae1fd67bd425c91346d244f8b8592d9964d3fcf4d96fa0a51de"
DEFAULT_IMAGE = PROJECT_ROOT / Path("target-firmware/prebuilt_4IN2/ble5_simple_peripheral_cc2640r2lp_app_FlashROM_StackLibrary.bin")
DEFAULT_LOADER = Path(r"C:\esp\openocd\contrib\loaders\flash\cc26xx\cc26x0_algo.inc")


class LoaderError(RuntimeError):
    pass


class FlashTap(Tap):
    def bits(self, items):
        # Collapse consecutive TMS-low clocks only when the state is stable.
        # Keep each transition a one-clock sequence for the probe's TAP tracker.
        groups = []
        offset = 0
        state = self.state
        while offset < len(items):
            tms, tdi = items[offset]
            count, value = 1, int(tdi)
            if not tms and state in ("DRSHIFT","IRSHIFT","IDLE"):
                while offset+count < len(items) and count < 64 and not items[offset+count][0]:
                    value |= int(items[offset+count][1]) << count
                    count += 1
            groups.append((int(tms),count,value))
            state = TRANSITIONS[state][int(tms)]
            offset += count
        payload = bytearray([0x14,len(groups)])
        for tms,count,value in groups:
            payload.append(0x80|(tms<<6)|(count&63))
            payload.extend(value.to_bytes((count+7)//8,"little"))
        reply = self.probe.command(payload)
        if len(reply) != 1+sum((count+7)//8 for _,count,_ in groups) or reply[0]:
            raise RuntimeError("Invalid packed TAP reply")
        output = []
        cursor = 1
        for _,count,_ in groups:
            size = (count+7)//8
            value = int.from_bytes(reply[cursor:cursor+size],"little")
            output.extend((value>>bit)&1 for bit in range(count))
            cursor += size
        self.state = state
        return output


def reset_target(probe):
    probe.command([0x10, 0, 0x80, 0, 0, 0, 0])
    time.sleep(0.15)
    probe.command([0x10, 0x80, 0x80, 0, 0, 0, 0])
    time.sleep(0.15)


def connect_target(probe, clock, expected_address):
    probe.ok([0x11, *clock.to_bytes(4, "little")])
    probe.ok([0x15, 1, 6])
    if probe.command([2, 3]) != b"\x03":
        raise RuntimeError("Probe rejected cJTAG")
    tap = FlashTap(probe)
    if tap.scan(False, 32) & 0x0FFFFFFF != 0x0B99A02F:
        raise RuntimeError("Wrong target ICEPick ID")
    tap.connect_icepick()
    tap.select_cpu()
    tap.scan(True, 10, 0x3FE)
    if tap.scan(False, 33) & 0xFFFFFFFF != 0x4BA00477:
        raise RuntimeError("Wrong CPU DAP ID")
    dap = RawDap(tap)
    dap.power_up()
    if dap.read32(0xE000ED00) != 0x412FC231:
        raise RuntimeError("Unexpected CPU core")
    dap.halt()
    address = read_bytes(dap, 0x500012E8, 8)[:6][::-1].hex(":").upper()
    if address != expected_address.upper():
        raise ValueError(f"Wrong connected target {address}")
    return dap


def erase_for_install(probe):
    reset_target(probe)
    probe.ok([0x11, *int(100_000).to_bytes(4, "little")])
    probe.ok([0x15, 1, 6])
    if probe.command([2, 3]) != b"\x03":
        raise RuntimeError("Probe rejected cJTAG")
    tap = Tap(probe)
    if tap.scan(False,32)&0x0fffffff != 0x0b99a02f:
        raise RuntimeError("Wrong ICEPick ID")
    tap.connect_icepick()
    tap.select_wuc()
    if tap.scan(True,10,0x3ff)&0x3f != 0x11:
        raise RuntimeError("Wrong WUC IR capture")
    marker=0xa5a5a5a5
    if tap.scan(False,40,marker)>>2 != marker:
        raise RuntimeError("Wrong WUC bypass length")
    for request in (0x02,0x20):
        tap.scan(True,10,0x3f1,"IRPAUSE")
        tap.scan(False,9,request,"DRPAUSE")
        tap.idle(20)
    print("Internal chip erase requested through WUC", flush=True)
    time.sleep(5)


def install_resumable(image, loader, address, clock, destination, stock_backup=None):
    # The TI loader initializes its mailboxes and buffer addresses itself.
    # Upload its initialized image, skipping the trailing empty SRAM buffers.
    code = loader.rstrip(b"\0")
    verified = bytearray()
    last_error = None
    failures = 0
    backup_checked = 0
    if stock_backup is not None:
        # Validate the saved stock image against live Flash before permitting
        # the one-time WUC erase. Continue verification after link errors.
        while backup_checked < len(stock_backup):
            try:
                with Probe() as probe:
                    reset_target(probe)
                    dap = connect_target(probe, clock, address)
                    for offset in range(backup_checked,len(stock_backup),1024):
                        if read_bytes(dap,offset,1024) != stock_backup[offset:offset+1024]:
                            raise ValueError(f"Stock backup differs from live Flash at {offset:#x}")
                        backup_checked += 1024
                        failures = 0
                        if backup_checked%32768==0:
                            print(f"Stock backup verified {backup_checked}/{len(stock_backup)}",flush=True)
            except (RuntimeError,usb.core.USBError):
                failures += 1
                if failures >= 8:
                    raise
        for attempt in range(4):
            try:
                with Probe() as probe:
                    reset_target(probe)
                    dap = connect_target(probe,clock,address)
                    # An interrupted erase may already have blanked the first
                    # page. In that case proceed straight to sector verification.
                    if dap.read32(0)==0xffffffff and dap.read32(4)==0xffffffff:
                        break
                    if not dap.read32(0x50003fdc) & 0x100:
                        raise ValueError("CCFG disallows the documented chip erase")
                    dap.write32(0xe000edf0,0xa05f0001)
                with Probe() as probe:
                    erase_for_install(probe)
                break
            except (RuntimeError,usb.core.USBError):
                if attempt==3:
                    raise
        failures = 0
    while len(verified) < len(image) and failures < 16:
        try:
            with Probe() as probe:
                reset_target(probe)
                dap = connect_target(probe, clock, address)
                start = len(verified)
                print(f"Target {address}, verified {start}/{len(image)}", flush=True)
                for offset in range(0, len(code), 512):
                    block = code[offset:offset+512]
                    dap.write_bytes(0x20000000+offset, block)
                    if read_bytes(dap, 0x20000000+offset, len(block)) != block:
                        raise RuntimeError(f"Loader verification failed at {offset:#x}")
                dap.run(0x20000000, 0x20004F00)
                time.sleep(0.05)
                if tuple(dap.read_words(0x20001BD8, 10)) != (0,0,0,0,0x20001C00,0,0,0,0,0x20002C00):
                    raise RuntimeError("SRAM helper initialization did not complete")
                index = 0
                for offset in range(start, len(image), 4096):
                    expected = image[offset:offset+4096]
                    actual = read_bytes(dap,offset,4096)
                    if any(current & wanted != wanted for current,wanted in zip(actual,expected)):
                        blocks = [(0,expected,3)]
                    else:
                        # Shorter writes can be recovered by matching the
                        # contents on the next connection without another erase.
                        blocks = [(pos,expected[pos:pos+512],2) for pos in range(0,4096,512)
                                  if actual[pos:pos+512]!=expected[pos:pos+512]]
                    for pos,block,command in blocks:
                        buf, params = ((0x20001C00,0x20001BD8),(0x20002C00,0x20001BEC))[index&1]
                        wait_empty(dap, params)
                        dap.write_bytes(buf,block)
                        if read_bytes(dap,buf,len(block))!=block:
                            raise RuntimeError(f"SRAM program buffer mismatch at {offset+pos:#x}")
                        dap.write_words(params, [offset+pos,len(block),command,0xFFFFFFFF])
                        wait_empty(dap, params)
                        if read_bytes(dap,offset+pos,len(block))!=block:
                            raise RuntimeError(f"Flash block mismatch at {offset+pos:#x}")
                        index ^= 1
                        failures = 0
                    actual = read_bytes(dap, offset, 4096)
                    if actual != expected:
                        raise RuntimeError(f"Flash mismatch at {offset:#x}")
                    verified.extend(actual)
                    failures = 0
                    print(f"Verified sector {offset:#07x}", flush=True)
                reset_target(probe)
        except LoaderError:
            raise
        except (RuntimeError, usb.core.USBError) as error:
            last_error = error
            failures += 1
            print(f"cJTAG interrupted: {error}", flush=True)
            if len(verified) == len(image):
                raise RuntimeError("Flash verified, but target reset failed") from error
    if len(verified) != len(image):
        raise RuntimeError(f"Stopped at {len(verified)}/{len(image)} verified bytes") from last_error
    destination.parent.mkdir(parents=True, exist_ok=True)
    destination.write_bytes(verified)
    print(f"VERIFIED full Flash SHA256: {hashlib.sha256(verified).hexdigest()}", flush=True)


def read_bytes(dap, address, count):
    data = bytearray()
    while len(data) < count:
        cursor = address + len(data)
        length = min(count - len(data), 1024 - (cursor & 1023))
        words = dap.read_words(cursor, (length + 3) // 4)
        data.extend(struct.pack(f"<{len(words)}I", *words)[:length])
    return bytes(data)


def wait_empty(dap, params, timeout=10):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        status = dap.read32(params + 12)
        if status == 0:
            return
        if status != 0xFFFFFFFF:
            raise LoaderError(f"TI Flash loader error: 0x{status:08X}")
        time.sleep(0.01)
    raise RuntimeError("TI Flash loader timed out")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--image", type=Path, default=None)
    parser.add_argument("--build-manifest", type=Path, help="source-build manifest matching --image; no legacy image patching")
    parser.add_argument("--validate-only", action="store_true", help="validate image/loader without opening USB or touching target")
    parser.add_argument("--panel", choices=("4in2", "2in13"), default="4in2")
    parser.add_argument("--require-address", help="refuse a target whose FCFG address does not match")
    parser.add_argument("--discard-original", action="store_true", help="explicitly authorized new M3 flash without original backup")
    parser.add_argument("--loader", type=Path, default=DEFAULT_LOADER)
    parser.add_argument("--prepare-only", action="store_true")
    parser.add_argument("--clock", type=int, default=1000000, help="cJTAG clock in Hz (10000..1000000)")
    parser.add_argument("--reset-before-attach", action="store_true", help="pulse target NRST before connecting")
    parser.add_argument("--resume-sectors", action="store_true", help="reconnect on link failure and verify each sector")
    parser.add_argument("--erase-backed-up-stock",type=Path,help="verify a full stock backup and use documented WUC chip erase once")
    parser.add_argument("--factory-address", action="store_true", help="verified fixed-address removal, preserving runtime NV; only changed sectors")
    parser.add_argument("--readback", type=Path, default=PROJECT_ROOT / "target-firmware/xl3n-programmed-readback.bin")
    args = parser.parse_args()
    if not 10000 <= args.clock <= 1000000:parser.error('--clock must be10000..1000000')
    if args.build_manifest and (args.image is None or args.factory_address):
        raise RuntimeError("Source build needs --image and must not use --factory-address")
    release_sha = IMAGE_SHA
    if args.panel == "2in13":
        from m3_image import ORIGINAL_SHA, factory_address_image
        release_sha = ORIGINAL_SHA
        args.image = args.image or PROJECT_ROOT / "target-firmware/prebuilt_2IN13/ble5_simple_peripheral_cc2640r2lp_app_FlashROM_StackLibrary.bin"
    else:
        args.image = args.image or DEFAULT_IMAGE
    image = args.image.read_bytes()
    if args.build_manifest:
        metadata = json.loads(args.build_manifest.read_text(encoding="utf-8"))
        expected_panel = "m3" if args.panel == "2in13" else "xl3n"
        if metadata.get("full_link_complete") is not True or metadata.get("panel") != expected_panel:
            raise RuntimeError("Source build incomplete or panel mismatch")
        release_sha = metadata.get("sha256")
        if image[0x1FFD0:0x1FFD8] != b"\xff" * 8:
            raise RuntimeError("Source image overrides the factory BLE address")
    if len(image) != 0x20000 or hashlib.sha256(image).hexdigest() != release_sha:
        raise RuntimeError("Image does not match the checked release/build manifest")
    if args.factory_address:
        if args.panel == "2in13":
            image = factory_address_image(image)
            backup = PROJECT_ROOT / "target-firmware/m3-bringup/before-flash-128k.bin"
            identity = PROJECT_ROOT / "target-firmware/m3-bringup/identity-and-backup.json"
            metadata = json.loads(identity.read_text(encoding="utf-8"))
            if not args.discard_original and (not metadata.get("backup_complete") or hashlib.sha256(backup.read_bytes()).hexdigest() != metadata.get("backup_sha256")):
                raise RuntimeError("M3 original Flash backup not verified")
        else:
            from factory_address_patch import patch
            image = patch((PROJECT_ROOT / "target-firmware/factory-address/before-address-change-128k.bin").read_bytes())
    image_sha = hashlib.sha256(image).hexdigest()
    stack, entry = struct.unpack_from("<2I", image)
    if not 0x20000000 < stack <= 0x20005000 or not entry & 1 or entry >= 0x20000:
        raise RuntimeError("Invalid Cortex-M3 vectors")
    erase_conf, _, dap0 = struct.unpack_from("<3I", image, 0x1FFDC)
    if not erase_conf & 0x100 or (dap0 >> 16) & 0xFF != 0xC5:
        raise RuntimeError("Image would disable chip erase or CPU debug access")
    loader = bytes(int(s, 16) for s in re.findall(r"0x([0-9a-fA-F]{2})(?=,|\s|$)", args.loader.read_text()))
    # OpenOCD's binary includes zero-initialized buffers through 0x20004C00.
    if not 512 < len(loader) <= 0x4C00 or loader[:2] != b"\x08\xb5":
        raise RuntimeError("Unexpected TI CC26x0 SRAM helper")
    print(f"Image verified: {image_sha}; SRAM helper {len(loader)} bytes", flush=True)
    if args.validate_only:
        print("Validation complete; USB not opened and target untouched", flush=True)
        return
    if args.resume_sectors:
        if not args.build_manifest or not args.require_address or args.prepare_only:
            parser.error("--resume-sectors needs a checked build manifest and exact target address")
        stock = args.erase_backed_up_stock.read_bytes() if args.erase_backed_up_stock else None
        if stock is not None and (len(stock)!=len(image) or len(set(stock))<16):
            parser.error("Initial erase needs a valid full stock backup")
        install_resumable(image, loader, args.require_address, args.clock, args.readback, stock)
        return
    if args.erase_backed_up_stock:
        parser.error("--erase-backed-up-stock needs --resume-sectors")
    with Probe() as probe:
        if args.reset_before_attach:
            probe.command([0x10, 0, 0x80, 0, 0, 0, 0])
            time.sleep(0.15)
            probe.command([0x10, 0x80, 0x80, 0, 0, 0, 0])
            time.sleep(0.15)
        probe.ok([0x11, *args.clock.to_bytes(4, "little")])
        probe.ok([0x15, 1, 6])
        if probe.command([2, 3]) != b"\x03":
            raise RuntimeError("Probe rejected cJTAG")
        tap = Tap(probe)
        if tap.scan(False, 32) & 0x0FFFFFFF != 0x0B99A02F:
            raise RuntimeError("Wrong target ICEPick ID")
        tap.connect_icepick()
        tap.select_cpu()
        tap.scan(True, 10, 0x3FE)
        if tap.scan(False, 33) & 0xFFFFFFFF != 0x4BA00477:
            raise RuntimeError("Wrong CPU DAP ID")
        dap = RawDap(tap)
        dap.power_up()
        if dap.read32(0xE000ED00) != 0x412FC231:
            raise RuntimeError("Unexpected CPU core")
        dap.halt()
        if args.require_address:
            raw_address = read_bytes(dap, 0x500012E8, 8)
            address = ":".join(f"{v:02X}" for v in raw_address[:6][::-1])
            if address.upper() != args.require_address.upper():
                raise RuntimeError(f"Wrong connected target {address}")
            print("Target FCFG BLE:", address, flush=True)
        try:
            sectors = list(range(0, len(image), 4096))
            if args.factory_address and args.panel == "4in2":
                original = (PROJECT_ROOT / "target-firmware/factory-address/before-address-change-128k.bin").read_bytes()
                current = bytearray()
                for address in range(0, len(image), 1024):
                    current.extend(read_bytes(dap, address, 1024))
                    if len(current) % 32768 == 0:
                        print(f"Pre-write backup {len(current)}/{len(image)}", flush=True)
                if bytes(current) not in (original, image):
                    raise RuntimeError("Live firmware changed since backup; refusing write")
                (PROJECT_ROOT / "target-firmware/factory-address/immediate-pre-write-backup.bin").write_bytes(current)
                sectors = [a for a in sectors if current[a:a+4096] != image[a:a+4096]]
                print("Changed Flash sectors:", [hex(a) for a in sectors], flush=True)
            dap.write_bytes(0x20000000, loader)
            if read_bytes(dap, 0x20000000, len(loader)) != loader:
                raise RuntimeError("SRAM helper readback mismatch")
            dap.run(0x20000000, 0x20004F00)
            time.sleep(0.05)
            expected = (0, 0, 0, 0, 0x20001C00, 0, 0, 0, 0, 0x20002C00)
            ready = tuple(dap.read_words(0x20001BD8, 10))
            print("Loader ready params:", [hex(v) for v in ready], flush=True)
            if ready != expected:
                raise RuntimeError("SRAM helper initialization did not complete")
            if args.prepare_only:
                dap.halt()
                print("SRAM execution verified; Flash unchanged", flush=True)
                return
            started = time.monotonic()
            for index, address in enumerate(sectors):
                buf = 0x20001C00 if not index & 1 else 0x20002C00
                params = 0x20001BD8 if not index & 1 else 0x20001BEC
                wait_empty(dap, params)
                dap.write_bytes(buf, image[address:address + 4096])
                # TI CMD_ERASE_AND_PROGRAM; status/full is committed last.
                dap.write_words(params, [address, 4096, 3, 0xFFFFFFFF])
                wait_empty(dap, params)
                print(f"Programmed sector 0x{address:05X}; {time.monotonic()-started:.1f}s", flush=True)
            dap.halt()
            readback = bytearray()
            for address in range(0, len(image), 1024):
                readback.extend(read_bytes(dap, address, 1024))
                if len(readback) % 16384 == 0:
                    print(f"Verified readback {len(readback)}/{len(image)}", flush=True)
            args.readback.parent.mkdir(parents=True, exist_ok=True)
            args.readback.write_bytes(readback)
            if readback != image:
                first = next(j for j in range(len(image)) if image[j] != readback[j])
                raise RuntimeError(f"Flash readback mismatch at {first:08X}")
            print(f"VERIFIED full Flash SHA256: {hashlib.sha256(readback).hexdigest()}", flush=True)
            # System reset uses ROM/CCFG initialization, not a direct jump.
            dap.write32(0xE000EDFC, 0)
            dap.write32(0xE000ED0C, 0x05FA0004)
            # From the SRAM helper, AIRCR reset alone left this M3 in ROM on
            # hardware. An external reset reliably starts its Flash application.
            probe.command([0x10, 0, 0x80, 0, 0, 0, 0])
            time.sleep(0.1)
            probe.command([0x10, 0x80, 0x80, 0, 0, 0, 0])
            time.sleep(0.1)
            print("System and physical NRST reset complete; pins released on exit", flush=True)
        except BaseException:
            try:
                dap.halt()
            except Exception:
                pass
            raise


if __name__ == "__main__":
    main()
