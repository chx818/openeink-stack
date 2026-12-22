"""Periodic deterministic calendar rules and optional configured weather."""

from datetime import datetime
import json
import logging
import os
from pathlib import Path
import time
import urllib.parse
import urllib.request

from production import configure_audit, ROOT
from rules import weather_changed
from service import Service
from storage import encode

CONDITION = {0: '晴', 1: '少云', 2: '多云', 3: '阴', 45: '雾', 48: '冻雾',
             51: '毛毛雨', 53: '毛毛雨', 55: '毛毛雨', 61: '小雨', 63: '中雨', 65: '大雨',
             71: '小雪', 73: '中雪', 75: '大雪', 80: '阵雨', 81: '阵雨', 82: '强阵雨',
             95: '雷暴', 96: '雷暴冰雹', 99: '强雷暴冰雹'}


def forecast(location, zone, opener=urllib.request.urlopen):
    query = urllib.parse.urlencode({
        'latitude': location['latitude'], 'longitude': location['longitude'], 'timezone': zone,
        'current': 'temperature_2m,weather_code', 'hourly': 'precipitation',
        'daily': 'temperature_2m_max,temperature_2m_min', 'forecast_days': 2,
    })
    with opener('https://api.open-meteo.com/v1/forecast?' + query, timeout=10) as response:
        data = json.load(response)
    current = data['current']
    samples = data['hourly']
    hour = current['time'][:13] + ':00'
    start = samples['time'].index(hour)
    code = current['weather_code']
    condition = CONDITION.get(code, '天气待更新')
    low, high = (round(data['daily'][f'temperature_2m_{k}'][0]) for k in ('min', 'max'))
    temp_range = f'{low}~{high}°'
    warning = condition if code in {65, 82, 95, 96, 99} else ''
    return {'condition': condition, 'range': temp_range, 'line': f'{condition} {temp_range}',
            'warning': warning, 'temp_c': current['temperature_2m'],
            'rain_next_3h': any((v or 0) > 0 for v in samples['precipitation'][start:start+3])}


def main():
    configure_audit()
    config = json.loads(Path(os.environ.get('EINK_CONFIG', ROOT / 'deploy' / 'config.json')).read_text(encoding='utf-8'))
    service = Service(config, os.environ.get('EINK_DB', '/var/lib/eink-gateway/state.sqlite3'))
    fetched = {}
    while True:
        now = time.monotonic()
        for site, location in config.get('weather', {}).items():
            if now < fetched.get(site, 0):
                continue
            try:
                data = forecast(location, service.tz.key)
                with service.storage.transaction(write=True) as db:
                    if weather_changed(service.storage.weather(db, site), data):
                        db.execute('INSERT OR REPLACE INTO weather VALUES (?, ?)', (site, encode(data)))
                fetched[site] = now + 3600
            except (OSError, KeyError, ValueError, TypeError):
                logging.error('weather fetch failed for site %s', site)
                fetched[site] = now + 300
        service.refresh_calendars()
        time.sleep(15 - time.time() % 15)


if __name__ == '__main__':
    main()
