"""Record authenticated gateway telemetry for a time-bounded stability run."""

import argparse
import json
import os
from pathlib import Path
import sys
import time
from urllib.request import Request, urlopen


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('base_url')
    parser.add_argument('gateway')
    parser.add_argument('output', type=Path)
    parser.add_argument('--hours', type=float, default=72)
    parser.add_argument('--interval', type=int, default=60)
    args = parser.parse_args()
    credential_dir = os.environ.get('CREDENTIALS_DIRECTORY')
    token = (Path(credential_dir, 'monitor-token').read_text().strip() if credential_dir
             else os.environ['EINK_MONITOR_TOKEN'])
    endpoint = args.base_url.rstrip('/') + '/v1/monitor/status'
    stop = time.monotonic() + args.hours * 3600
    boot_at = None
    reboot_count = samples = misses = 0
    minimum = maximum = None
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with args.output.open('a', encoding='utf-8', buffering=1) as log:
        while time.monotonic() < stop:
            at = time.time()
            entry = {'at': at}
            try:
                with urlopen(Request(endpoint, headers={'Authorization': f'Bearer {token}'}), timeout=15) as response:
                    state = json.load(response)
                if state['gateway_id'] != args.gateway:
                    raise ValueError('unexpected gateway')
                if not state['online']:
                    raise ValueError('gateway offline')
                health = state['health']
                uptime, heap = health['uptime_s'], health['heap_free']
                observed_boot = state['last_seen'] - uptime
                if boot_at is not None and observed_boot - boot_at > 10:
                    reboot_count += 1
                boot_at = observed_boot
                minimum = heap if minimum is None else min(minimum, heap)
                maximum = heap if maximum is None else max(maximum, heap)
                entry.update({key: health.get(key) for key in ('uptime_s', 'heap_free', 'psram_free', 'reset_reason', 'wifi_rssi')})
                samples += 1
            except (OSError, ValueError, KeyError) as error:
                entry['error'] = type(error).__name__ + ': ' + str(error)
                misses += 1
            log.write(json.dumps(entry) + '\n')
            delay = min(max(0, args.interval - (time.time() - at)), max(0, stop - time.monotonic()))
            time.sleep(delay)
        summary = {'samples': samples, 'misses': misses, 'reboots': reboot_count, 'heap_min': minimum, 'heap_max': maximum}
        log.write(json.dumps({'summary': summary}) + '\n')
        print(json.dumps(summary))
    return int(not samples or reboot_count > 0)


if __name__ == '__main__':
    sys.exit(main())
