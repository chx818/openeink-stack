"""Reproducible four-byte patch for the checked ihopebleepd 4IN2 release.

Skip only the fixed-BDADDR HCI call. The BLE stack then uses unmodified
FCFG factory identity because the release CCFG BLE override remains FF.
Full IAR rebuild is unavailable locally; corresponding source is also fixed.
"""
import hashlib
from project_paths import PROJECT_ROOT
ORIGINAL_SHA="1b93c4f5230c5ae1fd67bd425c91346d244f8b8592d9964d3fcf4d96fa0a51de"
OFFSET=0xACDE
BEFORE=bytes.fromhex("fcf746fd")
AFTER=bytes.fromhex("00bf00bf")
def patch(original):
    release=(PROJECT_ROOT / "target-firmware/prebuilt_4IN2/ble5_simple_peripheral_cc2640r2lp_app_FlashROM_StackLibrary.bin").read_bytes()
    if len(original)!=0x20000 or hashlib.sha256(release).hexdigest()!=ORIGINAL_SHA:
        raise RuntimeError("Not the verified 4IN2 image")
    normalized=bytearray(original)
    # Runtime has populated one BLE NV sector. Preserve it byte for byte;
    # every other byte must still match the checked release.
    normalized[0x1E000:0x1F000]=release[0x1E000:0x1F000]
    if bytes(normalized)!=release:
        raise RuntimeError("Firmware differs outside the observed BLE NV sector")
    if original[0xB260:0xB266]!=bytes(range(6)) or original[OFFSET:OFFSET+4]!=BEFORE:
        raise RuntimeError("Fixed-address initialization no longer matches")
    if original[0x1FFD0:0x1FFD8]!=bytes([255])*8:
        raise RuntimeError("CCFG BLE override is not blank")
    # ADDW R1,PC -> test-address constant; copy array to SP+12;
    # R2=SP+12; original BL generic HCI dispatcher. Ignore unused return.
    if original[0xACD0:0xACDE]!=bytes.fromhex("03a8dff85015c0e90023102003aa"):
        raise RuntimeError("Call-site dataflow differs")
    out=bytearray(original);out[OFFSET:OFFSET+4]=AFTER
    return bytes(out)
