"""Provision Wi-Fi over USB. S3 standalone mode needs no VPS token."""

import argparse
import getpass
import json
import time

import serial


def web_password(prompt):
    password = getpass.getpass(prompt)
    if not 16 <= len(password) <= 64 or not all(32 <= ord(ch) <= 126 for ch in password):
        raise SystemExit('Expected 16–64 printable ASCII characters.')
    return password


def settings_for(args):
    if args.set_web_password:
        return {'op': 'web_password', 'password': web_password('New web password (16–64 printable ASCII characters): ')}
    settings = {'op':'configure','ssid':input('Wi-Fi SSID: '),'password':getpass.getpass('Wi-Fi password: ')}
    if args.local:
        settings.update(local_only=True,web_password=web_password('S3 web admin password (16–64 printable ASCII characters): '))
    else:
        settings['token']=getpass.getpass('Gateway token: ')
    return settings


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('port', help='USB serial port such as COM6')
    group=parser.add_mutually_exclusive_group()
    group.add_argument('--set-web-password', action='store_true', help='Change only the S3 web password')
    group.add_argument('--local',action='store_true',help='S3 only, provision Wi-Fi and admin password without a VPS')
    args = parser.parse_args()
    settings = settings_for(args)
    with serial.Serial(port=None, baudrate=115200, timeout=1) as port:
        port.port = args.port
        port.dtr = False
        port.rts = False
        port.open()
        time.sleep(2)
        port.reset_input_buffer()
        port.write((json.dumps(settings, ensure_ascii=False) + '\n').encode())
        for _ in range(12):
            result = port.readline().decode(errors='replace').strip()
            if result == 'CONFIG_SAVED':
                print('Gateway configuration saved.')
                return
            if result.startswith('CONFIG_'):
                raise SystemExit(result)
    raise SystemExit('Gateway did not acknowledge configuration.')


if __name__ == '__main__':
    main()
