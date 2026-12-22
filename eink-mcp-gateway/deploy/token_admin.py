"""Generate or rotate a token. Cleartext is returned once on stdout."""

import argparse
import re
import hashlib
import json
from pathlib import Path
import os
import secrets
import tempfile


def select_hashes(state, scope, action, grants, gateways):
    if scope.startswith('client:'):
        name = scope[7:]
        if not re.fullmatch(r'[a-z0-9][a-z0-9_-]{0,63}', name):
            raise ValueError('invalid client ID')
        clients = state.setdefault('clients', {})
        if name not in clients:
            if action != 'issue' or not any(grants.values()):
                raise ValueError('new client requires at least one permission')
            for kind, items in grants.items():
                for item in items:
                    if kind == 'preview':
                        gateway, _, item = item.partition('/')
                        if gateway not in gateways:
                            raise ValueError('unknown preview gateway')
                    if not re.fullmatch(r'[a-z0-9][a-z0-9_-]{0,63}', item):
                        raise ValueError('invalid permission ID')
            clients[name] = dict(grants, hashes=[])
        elif any(grants.values()):
            raise ValueError('rotation keeps permissions. Use a new client ID to change scope')
        return clients[name]['hashes']
    if any(grants.values()) or action == 'revoke':
        raise ValueError('permission flags and revoke require client:<ID>')
    if scope == 'muse':
        return state['muse']
    monitor = scope.startswith('monitor:')
    gateway = scope.removeprefix('monitor:')
    if gateway not in gateways:
        raise ValueError('unknown gateway ID')
    group = state.setdefault('monitors', {}) if monitor else state['gateways']
    return group.setdefault(gateway, [])


def main():
    import fcntl
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=['issue', 'retire', 'revoke'])
    parser.add_argument('scope', help='muse, a configured gateway ID, monitor:<gateway ID>, or client:<ID>')
    parser.add_argument('--config', type=Path, default=Path('/etc/eink-gateway/config.json'))
    parser.add_argument('--file', type=Path, default=Path('/etc/eink-gateway/tokens.json'))
    for flag in ('read', 'write', 'preview'):
        parser.add_argument('--'+flag, action='append', default=[])
    args = parser.parse_args()
    grants = dict(read=args.read, write=args.write, preview=args.preview)
    gateways = json.loads(args.config.read_text(encoding='utf-8'))['gateways'] if args.scope!='muse' else {}
    args.file.parent.mkdir(parents=True, exist_ok=True)
    os.umask(0o077)
    with args.file.with_suffix('.lock').open('a') as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        state = json.loads(args.file.read_text(encoding='utf-8')) if args.file.exists() else {'muse': [], 'gateways': {}}
        try:
            values = select_hashes(state, args.scope, args.action, grants, gateways)
        except ValueError as exc:
            parser.error(str(exc))
        if args.action == 'issue' and len(values) >= 2:
            parser.error('retire the old hash before starting another rotation')
        token = None
        if args.action == 'issue':
            token = secrets.token_urlsafe(32)
            values.insert(0, hashlib.sha256(token.encode()).hexdigest())
        elif args.action == 'revoke':
            del state['clients'][args.scope[7:]]
        else:
            del values[1:]
        with tempfile.NamedTemporaryFile(dir=args.file.parent, mode='w', encoding='utf-8', delete=False) as output:
            path = Path(output.name)
            json.dump(state, output)
            if args.file.exists():
                owner = args.file.stat()
                os.fchown(output.fileno(), owner.st_uid, owner.st_gid)
            os.fchmod(output.fileno(), 0o640)
        path.replace(args.file)
    if token:
        print(token)


if __name__ == '__main__':
    main()
