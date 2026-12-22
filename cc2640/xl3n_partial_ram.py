"""Bounded, one-shot black/white differential experiment; Flash is unchanged.

Uses the HINK-E042A13-A0 sample LUT attached to GxEPD2 discussion 107.
The sample is for a mono panel; this is an experiment on a BWR panel, not a
claim of manufacturer support. A full colour reference frame precedes it.
"""
import argparse
import json
from pathlib import Path
import re
import struct
import time

from cjtag_diagnose import Probe
from cjtag_flash import read_bytes
from cjtag_target import Tap, RawDap
from make_xl3n_test_macros import planes
from project_paths import PROJECT_ROOT

ROOT = PROJECT_ROOT / "target-firmware/partial-reference"
BASE = 0x20002000


class Panel:
    def __init__(self, dap):
        self.dap = dap
        self.records = []

    def operation(self, op, payload=b"", timeout=35):
        if len(payload) > 1024:
            raise ValueError("Mailbox overflow")
        if payload:
            self.dap.write_bytes(BASE + 32, payload)
        self.dap.write32(BASE + 8, len(payload))
        self.dap.write32(BASE + 4, op)
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            state = self.dap.read_words(BASE, 8)
            if state[1] == 0:
                self.records.append({"op": op, "command": payload[:1].hex(),
                                     "length": len(payload), "status": state[3],
                                     "result": state[4], "cycles": state[5], "busy": state[6]})
                if state[3]:
                    raise RuntimeError(f"RAM helper error: {state}")
                return state
            time.sleep(0.01)
        raise RuntimeError("RAM helper mailbox timeout")

    def command(self, cmd, data=b""):
        return self.operation(2, bytes([cmd]) + bytes(data))

    def data(self, data):
        for offset in range(0, len(data), 1024):
            self.operation(3, data[offset:offset + 1024])

    def wait(self):
        return self.operation(4)

    def window(self, x=0, width=400, y=299, height=300):
        end = y-height+1
        self.command(0x11, [1])
        self.command(0x44, [x//8, (x+width-1)//8])
        self.command(0x45, [y&255, y>>8, end&255, end>>8])
        self.command(0x4E, [x//8])
        self.command(0x4F, [y&255, y>>8])

    def frame(self, opcode, data):
        self.window()
        self.command(opcode)
        self.data(data)

    def refresh(self, label):
        self.command(0x22, [0xC7])
        self.command(0x20)
        result = self.wait()
        print(label, "busy completed; wait seconds", round(result[5]/48000000, 3), flush=True)


def lut():
    text = (ROOT/"drive/EPaperDrive.h").read_text(errors="replace")
    array = re.search(r"LUTDefault_part_opm42\[\]\s*=\s*\{(.*?)\};", text, re.S)[1]
    array = re.sub(r"//[^\n]*", "", array)
    values = bytes(int(v,16) for v in re.findall(r"0x([0-9a-fA-F]+)", array))
    if len(values) != 71 or values[0] != 0x32:
        raise RuntimeError("Reference LUT format differs")
    # Equal old/new pixels have zero source drive; VCOM is zero as in sample.
    if values[1:8] != bytes(7) or values[22:36] != bytes(14):
        raise RuntimeError("Reference does not suppress unchanged pixels")
    return values[1:]


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--stage", choices=("probe","test","revert"), default="probe")
    args=parser.parse_args()
    wave=lut()
    if args.stage=="revert":
        prior=json.loads((ROOT/"ram-test-result.json").read_text())
        if prior.get("patch_native")!={"x":40,"y":40,"width":64,"height":40}:
            raise RuntimeError("No matching black-patch test record to reverse")
    result={"stage":args.stage,"flash_modified":False,"physical_result":None}
    with Probe() as probe:
        probe.idle()
        probe.ok([0x11,*int(100000).to_bytes(4,"little")]);probe.ok([0x15,1,6])
        if probe.command([2,3])!=b"\x03":raise RuntimeError("cJTAG rejected")
        tap=Tap(probe)
        ident=tap.scan(False,32)
        print("ICEPick",hex(ident),flush=True)
        if ident&0xfffffff!=0xb99a02f:raise RuntimeError("No matching target response")
        tap.connect_icepick();tap.select_cpu();tap.scan(True,10,0x3fe)
        if tap.scan(False,33)&0xffffffff!=0x4ba00477:raise RuntimeError("Wrong DAP")
        dap=RawDap(tap);dap.power_up();dap.halt()
        probe.ok([0x11,*int(1000000).to_bytes(4,"little")])
        panel=Panel(dap)
        try:
            reference=(PROJECT_ROOT / "target-firmware/prebuilt_4IN2/ble5_simple_peripheral_cc2640r2lp_app_FlashROM_StackLibrary.bin").read_bytes()
            if read_bytes(dap,0,64)!=reference[:64]:raise RuntimeError("Unexpected Flash vectors")
            print("GPIO peripheral clock:",hex(dap.read32(0x40082048)),flush=True)
            # A running BLE application can have GPIO's peripheral power domain
            # off even while the clock gate remains set. Wake it before GPIO IO.
            dap.write32(0x40082138,1)
            deadline=time.monotonic()+2
            while not dap.read32(0x4008214c)&1:
                if time.monotonic()>deadline:raise RuntimeError("Peripheral power domain did not wake")
            dap.write32(0x40082048,dap.read32(0x40082048)|1)
            dap.write32(0x40082028,1)
            print("GPIO power domain on",flush=True)
            code=(ROOT/"ram_epd.bin").read_bytes()
            dap.write_bytes(0x20000000,code)
            if read_bytes(dap,0x20000000,len(code))!=code:raise RuntimeError("RAM code mismatch")
            dap.write32(BASE,0)
            dap.run(0x20000000,0x20004f00)
            time.sleep(.05)
            if dap.read32(BASE)!=0x45504431:raise RuntimeError("RAM helper not running")
            panel.operation(1)
            print("Panel status before software reset",hex(panel.operation(5)[4]),flush=True)
            panel.command(0x12);panel.wait()
            status=panel.operation(5)[4]
            print("Panel status after software reset",hex(status),flush=True)
            if status in (0,255):raise RuntimeError("No credible controller status")
            if args.stage=="probe":
                print("RAM controller communication verified; no display activation",flush=True)
                return
            panel.command(0x74,[0x54]);panel.command(0x7e,[0x3b])
            panel.command(0x01,[0x2b,1,0]);panel.command(0x3c,[1]);panel.command(0x2c,[0x5a])
            panel.command(0x18,[0x80]);panel.command(0x22,[0xb1]);panel.command(0x20);panel.wait()
            bw,red=planes("test")
            if args.stage=="test":
                panel.frame(0x24,bw);panel.frame(0x26,red)
                panel.refresh("Full reference frame")
            # Reuse the red RAM as old monochrome frame for 2-bit transition LUT.
            # Equal source bits outside the rectangle select no-drive LUT0/3.
            new=bytearray(bw)
            for y in range(40,80):
                for xbyte in range(5,13):
                    offset=(299-y)*50+xbyte
                    if red[offset]:raise RuntimeError("Test patch overlaps red pixels")
                    new[offset]=0
            old, target=(new,bw) if args.stage=="revert" else (bw,new)
            panel.frame(0x26,old)
            panel.frame(0x24,target)
            panel.command(0x21,[0])
            panel.command(0x3c,[0xc0]) # border high impedance
            # Keep known working ihopebleepd BW voltage/timing values; do not
            # copy unrelated mono panel voltages or any OTP-selection writes.
            panel.command(0x03,[0x15]);panel.command(0x04,[0x41,0xa8,0x32])
            panel.command(0x3a,[0x30]);panel.command(0x3b,[0x0a])
            panel.command(0x32,wave)
            panel.refresh("Reverse black patch to white" if args.stage=="revert" else "One black/white differential patch")
            result["patch_native"]={"x":40,"y":40,"width":64,"height":40}
            result["lut_source"]="GxEPD2 discussion 107, drive.zip LUTDefault_part_opm42"
            print("Experiment done: black rectangle should disappear" if args.stage=="revert" else "Experiment done: look for a black rectangle in the white band; inspect red for changes",flush=True)
        finally:
            try:panel.operation(6,timeout=2)
            except Exception:pass
            dap.halt()
            dap.write32(0xe000edfc,0)
            dap.write32(0xe000ed0c,0x05fa0004)
            result["records"]=panel.records
            (ROOT/f"ram-{args.stage}-result.json").write_text(json.dumps(result,indent=2))
            print("Original Flash firmware reset; temporary SRAM code removed from execution",flush=True)


if __name__=="__main__":main()
