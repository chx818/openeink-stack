"""Run the original HTTP contract against disposable state and credentials."""

import hashlib
import json
import os
from pathlib import Path
import secrets
import subprocess
import sys
import tempfile
from threading import Thread

from werkzeug.serving import make_server

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'vps'))
from production import create_app


def main():
    with tempfile.TemporaryDirectory() as scratch:
        path = Path(scratch)
        muse, gateway = (secrets.token_urlsafe(32) for _ in range(2))
        hashed = lambda value: hashlib.sha256(value.encode()).hexdigest()
        auth = path / 'tokens.json'
        auth.write_text(json.dumps({'muse': [hashed(muse)], 'gateways': {'gw-office': [hashed(gateway)]}}))
        app = create_app(db_path=path / 'state.sqlite3', auth_path=auth,
                         now=lambda: 1797217200, write_interval=0)
        with make_server('127.0.0.1', 0, app) as server:
            listener = Thread(target=server.serve_forever, daemon=True)
            listener.start()
            try:
                env = dict(os.environ, EINK_BASE_URL=f'http://127.0.0.1:{server.server_port}',
                           EINK_MUSE_TOKEN=muse, EINK_GATEWAY_TOKEN=gateway)
                return subprocess.run([sys.executable, str(ROOT / 'codex-spec' / 'contract_tests.py')],
                                      env=env, check=False).returncode
            finally:
                server.shutdown()
                listener.join()


if __name__ == '__main__':
    sys.exit(main())
