"""通过 USB 设置 S3 和风天气。凭据只在交互提示中输入。"""
import argparse
from decimal import Decimal, InvalidOperation, ROUND_HALF_UP
import getpass
import json
from pathlib import Path
import re
import sys
import time
import warnings

import serial
from serial.tools import list_ports


def hidden(prompt):
    with warnings.catch_warnings():
        warnings.simplefilter("error", getpass.GetPassWarning)
        return getpass.getpass(prompt).strip()


def coordinate(value, limit):
    try:
        number = Decimal(value)
        if number.is_finite() and abs(number) <= limit:
            return int((number * 100).quantize(Decimal("1"), rounding=ROUND_HALF_UP))
    except InvalidOperation:
        pass
    raise ValueError("经纬度无效")


def host(value):
    name = value.lower().strip().removeprefix("https://").rstrip("/")
    if len(name) > 120 or not re.fullmatch(
            r"(?:[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?\.)+qweatherapi\.com", name):
        raise ValueError("请输入专属 API Host，不能带端口、路径或参数")
    return name


def jwt_seed():
    from cryptography.hazmat.primitives import serialization as fmt
    from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
    path = input("Ed25519 私钥 PEM 文件路径，回车在内存中新建密钥对 > ").strip().strip('"')
    if path:
        data = Path(path).read_bytes()
        password = hidden("PEM 密码，未加密则回车 > ").encode() or None
        try:
            key = fmt.load_pem_private_key(data, password)
        except (ValueError, TypeError):
            raise ValueError("私钥或 PEM 密码无效") from None
        if not isinstance(key, Ed25519PrivateKey):
            raise ValueError("必须是 Ed25519 私钥")
    else:
        key = Ed25519PrivateKey.generate()
        print("把下方公钥添加到和风控制台。新私钥只会保存到 S3，丢失需重新配对。")
        print(key.public_key().public_bytes(fmt.Encoding.PEM, fmt.PublicFormat.SubjectPublicKeyInfo).decode())
    return key.private_bytes(fmt.Encoding.Raw, fmt.PrivateFormat.Raw, fmt.NoEncryption()).hex()


def settings(mode, gateway, reuse):
    msg = dict(op="qw_config", gateway=gateway, mode=mode)
    if mode == "off":
        return msg
    if reuse:
        msg["reuse"] = True
    else:
        msg.update(host=host(hidden("和风控制台专属 API Host（隐藏输入）> ")),
                   lat=coordinate(input("纬度，北纬为正 > "), 90),
                   lon=coordinate(input("经度，东经为正 > "), 180))
    if mode == "key":
        msg["secret"] = hidden("API Key（隐藏输入）> ")
        if not re.fullmatch(r"[A-Za-z0-9_-]{8,128}", msg["secret"]):
            raise ValueError("API Key 格式无效")
    else:
        msg["secret"] = jwt_seed()
        msg["iss"] = input("开发者 ID（Q 开头）> ").strip()
        msg["sub"] = input("项目 ID > ").strip()
        msg["kid"] = input("JWT 凭据 ID > ").strip()
        if not re.fullmatch(r"Q[A-Za-z0-9]{9}", msg["iss"]) or not all(
                re.fullmatch(r"[A-Za-z0-9_-]{1,32}", msg[k]) for k in ("sub", "kid")):
            raise ValueError("请核对开发者、项目和凭据 ID")
    return msg


def receive(port, prefix, seconds=45):
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        line = port.readline().strip()
        if line.startswith(prefix):
            return line
    raise TimeoutError("未收到网关回执，请检查 USB 连接及 S3 固件版本")


def write(port, msg):
    data = json.dumps(msg, separators=(",", ":")).encode() + b"\n"
    if len(data) > 768:
        raise ValueError("配置过长")
    port.write(b'\n{"op":"qw_info"}\n')
    if receive(port, b"QW_V1 ") != b"QW_V1 " + msg["gateway"].encode():
        raise ValueError("网关 ID 不符，已停止")
    port.write(data)
    if receive(port, b"QW_") != b"QW_SAVED":
        raise ValueError("S3 未确认保存，请检查参数和网关自检")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=["key", "jwt", "off"], nargs="?", default="key")
    parser.add_argument("--port", help="例如 COM6，默认自动识别唯一 USB 串口")
    parser.add_argument("--gateway", default="gw-home")
    parser.add_argument("--reuse", action="store_true", help="保留已设地点和 Host，仅换凭据")
    args = parser.parse_args()
    ports = [p.device for p in list_ports.comports() if p.vid is not None]
    if not args.port and len(ports) != 1:
        raise ValueError("请连接家庭 S3 的 USB 数据线，多个串口时用 --port 指定。当前 USB 串口 " +
                         (", ".join(ports) or "无"))
    ports_by_upper = {p.upper(): p for p in ports}
    device = ports_by_upper.get((args.port or ports[0]).upper())
    if device is None:
        raise ValueError("仅允许本机 USB 串口")
    if not sys.stdin.isatty():
        raise ValueError("请在本机终端运行，禁止重定向输入")
    print(f"目标 {args.gateway}  ·  {device}  ·  {args.mode}")
    if args.mode == "off":
        print("将删除网关上的和风配置和天气缓存，恢复原有 VPS 五行内容。")
    else:
        print("将替换已有和风凭据。请在网关或 VPS 后台查看预计请求量并调整更新频率。")
    msg = settings(args.mode, args.gateway, args.reuse)
    with serial.Serial(port=None, baudrate=115200, timeout=1, write_timeout=5) as port:
        port.port, port.dtr, port.rts = device, False, False
        port.open()
        time.sleep(2)
        port.reset_input_buffer()
        write(port, msg)
    print("S3 已确认保存。请在网关管理页查看实际请求结果。")


if __name__ == "__main__":
    try:
        main()
    except (KeyboardInterrupt, EOFError, getpass.GetPassWarning):
        sys.exit("输入已取消")
    except (ValueError, TimeoutError) as error:
        sys.exit(str(error))
    except OSError:
        sys.exit("文件或 USB 串口操作失败，请检查连接和文件路径")
