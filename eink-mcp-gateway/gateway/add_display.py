"""Add a supported BLE display to the local firmware table and VPS registry."""

import argparse
import json
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "gateway/include/displays.h"
ROW = re.compile(
    r'^\s*\{"([a-z0-9-]+)",\s*"([0-9A-Fa-f:]+)",\s*PanelKind::(M3|Xl3),\s*(true|false)'
    r'(?:,\s*(?:true|false|nullptr|"[A-Za-z0-9_-]*")){0,6}\s*\},\s*$'
)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("address", help="BLE address, for example 12:34:56:78:9A:BC")
    parser.add_argument("--model", choices=["m3", "xl3"], required=True)
    parser.add_argument("--id", help="Display ID. Defaults to the model and complete BLE address.")
    parser.add_argument("--gateway", default="gw-office")
    parser.add_argument("--header", type=Path,
                        help="Firmware display header. Defaults to home_displays.h for gw-home, otherwise displays.h.")
    parser.add_argument("--registry", type=Path, default=ROOT / "deploy/config.local.json",
                        help="Local registry to update. Defaults to a copy of deploy/config.json.")
    parser.add_argument("--local-clock", action="store_true", help="Enable the minute clock on this M3.")
    args = parser.parse_args()
    address = args.address.upper()
    if not re.fullmatch(r"(?:[0-9A-F]{2}:){5}[0-9A-F]{2}", address) or address == "00:00:00:00:00:00":
        parser.error("enter a nonzero BLE MAC address in AA:BB:CC:DD:EE:FF format")
    display_id = args.id or args.model + "-" + address.replace(":", "").lower()
    if not re.fullmatch(r"[a-z0-9][a-z0-9-]{0,63}", display_id):
        parser.error("display IDs use lowercase letters, digits and hyphens")

    source = args.registry if args.registry.exists() else ROOT / "deploy/config.json"
    registry = json.loads(source.read_text(encoding="utf-8"))
    if args.gateway not in registry["gateways"]:
        parser.error("gateway does not exist in the selected VPS registry")
    if args.registry.resolve() == (ROOT / "deploy/config.json").resolve():
        parser.error("write to a local registry file; deploy/config.json is the public example")

    header_path = args.header or (
        ROOT / "gateway/include/home_displays.h" if args.gateway == "gw-home" else HEADER
    )
    header = header_path.read_text(encoding="utf-8") if header_path.exists() else (
        "#pragma once\n\nconstexpr DisplayConfig Displays[] = {\n};\n"
    )
    rows = [match.groups() for line in header.splitlines() if (match := ROW.fullmatch(line))]
    if any(row[0] == display_id or row[1].upper() == address for row in rows):
        parser.error("display ID or MAC is already listed in the firmware table")
    if len(rows) >= 16 or header.count("\n};") != 1:
        parser.error("expected a firmware table with one closing brace and fewer than 16 entries")

    profile = registry["displays"].get(display_id)
    kind, prototype = ("M3", "stellar-m3") if args.model == "m3" else ("Xl3", "stellar-xl3")
    defaults = json.loads((ROOT / "deploy/config.json").read_text(encoding="utf-8"))["displays"][prototype]
    if profile is not None:
        keys = ("width", "height", "colors")
        if profile["gateway_id"] != args.gateway or any(profile[key] != defaults[key] for key in keys):
            parser.error("the existing display ID is assigned to a different gateway or model")
    else:
        profile = {**defaults, "gateway_id": args.gateway, "local_clock": args.local_clock}
        profile.pop("automatic_calendar", None)
        registry["displays"][display_id] = profile

    local_clock = args.local_clock or bool(profile.get("local_clock"))
    if local_clock and args.model != "m3":
        parser.error("only M3 supports the locally rendered minute clock")
    if local_clock and any(row[3] == "true" for row in rows):
        parser.error("the firmware table already has a minute clock")
    if local_clock:
        profile["local_clock"] = True
    line = f'    {{"{display_id}", "{address}", PanelKind::{kind}, {str(local_clock).lower()}}},'
    args.registry.parent.mkdir(parents=True, exist_ok=True)
    args.registry.write_text(json.dumps(registry, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    header_path.write_text(header.replace("\n};", f"\n{line}\n}};"), encoding="utf-8")
    print(f"Added {display_id}. Firmware table: {header_path}. VPS registry: {args.registry}.")


if __name__ == "__main__":
    main()
