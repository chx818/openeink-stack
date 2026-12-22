"""HTTPS reverse-proxy application. Run behind Caddy on loopback."""

from collections import OrderedDict, deque
from functools import wraps
from pathlib import Path
from threading import Lock
import hashlib
import hmac
import json
import logging
import os
import re
import time

from flask import Flask, Response, g, jsonify, request
from jsonschema import Draft202012Validator, FormatChecker
from werkzeug.exceptions import HTTPException

from content import digest
from service import APIError, Service
from templates import TemplateError
from storage import encode
import local_snapshot

ROOT = Path(__file__).resolve().parents[1]
AUDIT = logging.getLogger('eink.audit')
SLUG = r'^[a-z0-9][a-z0-9-]{0,63}$'


def strict_schema(filename):
    schema = json.loads((ROOT / 'codex-spec' / 'schemas' / filename).read_text(encoding='utf-8'))
    return Draft202012Validator(schema, format_checker=FormatChecker())


SCHEMAS = {name: strict_schema(f'{name}.schema.json')
           for name in ('set_desired_content', 'day_plan', 'poll', 'ack', 'weather')}
SCHEMAS['get_state'] = Draft202012Validator({'type': 'object', 'required': ['display_id'],
    'properties': {'display_id': {'type': 'string', 'pattern': SLUG}}, 'additionalProperties': False})


def validate(name, body):
    if not SCHEMAS[name].is_valid(body):
        raise APIError(400, f'invalid {name} request')


def request_body():
    body = request.get_json(silent=True)
    if not isinstance(body, dict):
        raise APIError(400, 'expected a JSON object')
    try:
        encode(body).encode('utf-8')
    except (ValueError, RecursionError):
        raise APIError(400, 'invalid JSON values') from None
    return body


class Limits:
    def __init__(self, cap):
        self.global_requests = deque()
        self.failed = OrderedDict()
        self.cap = cap
        self.lock = Lock()

    def global_allowed(self):
        now = time.monotonic()
        with self.lock:
            while self.global_requests and self.global_requests[0] <= now - 60:
                self.global_requests.popleft()
            if len(self.global_requests) >= self.cap:
                return False
            self.global_requests.append(now)
            return True

    def check(self, ip, *, failure=False):
        now = time.monotonic()
        with self.lock:
            attempts, blocked = self.failed.get(ip, (deque(), 0))
            if blocked > now:
                return False
            if failure:
                while attempts and attempts[0] <= now - 60:
                    attempts.popleft()
                attempts.append(now)
                self.failed[ip] = (attempts, now + 300 if len(attempts) >= 10 else 0)
                self.failed.move_to_end(ip)
                if len(self.failed) > 4096:
                    self.failed.popitem(last=False)
            return True


def load_auth(path, gateways):
    data = json.loads(Path(path).read_text(encoding='utf-8'))
    if (not {'muse', 'gateways'} <= set(data) <= {'muse', 'gateways', 'monitors', 'clients'} or
            set(data['gateways']) - set(gateways) or set(data.get('monitors', {})) - set(gateways)):
        raise ValueError('invalid token scope configuration')
    scopes = [('muse', None, data['muse'])]
    scopes += [('gateway', gateway, values) for gateway, values in data['gateways'].items()]
    scopes += [('monitor', gateway, values) for gateway, values in data.get('monitors', {}).items()]
    clients = data.get('clients', {})
    if not isinstance(clients, dict):
        raise ValueError('invalid API clients')
    for ident, grant in clients.items():
        if (not re.fullmatch(r'[a-z0-9][a-z0-9_-]{0,63}', ident) or not isinstance(grant, dict)
                or set(grant) != {'hashes', 'read', 'write', 'preview'}):
            raise ValueError('invalid API client')
        for key in ('read', 'write', 'preview'):
            if not isinstance(grant[key], list):
                raise ValueError('expected a permission list')
            for value in grant[key]:
                if not isinstance(value, str):
                    raise ValueError('invalid permission')
                if key == 'preview':
                    gateway, _, value = value.partition('/')
                    if gateway not in gateways:
                        raise ValueError('unknown preview gateway')
                if not re.fullmatch(r'[a-z0-9][a-z0-9_-]{0,63}', value):
                    raise ValueError('invalid permission ID')
        scopes.append(('client', grant, grant['hashes']))
    result = []
    seen = set()
    for scope, gateway, values in scopes:
        if not isinstance(values, list) or len(values) > 2:
            raise ValueError('expected up to two hashes per scope')
        for value in values:
            if not isinstance(value, str) or not re.fullmatch(r'[0-9a-f]{64}', value) or value in seen:
                raise ValueError('invalid or duplicate token hash')
            seen.add(value)
            result.append((scope, gateway, value))
    return tuple(result)


def create_app(config=None, *, db_path=None, auth_path=None, now=time.time, write_interval=None):
    config = config or json.loads(Path(os.environ.get('EINK_CONFIG', ROOT / 'deploy' / 'config.json')).read_text(encoding='utf-8'))
    auth_path = auth_path or os.environ.get('EINK_TOKEN_HASHES', '/etc/eink-gateway/tokens.json')
    db_path = db_path or os.environ.get('EINK_DB', '/var/lib/eink-gateway/state.sqlite3')
    load_auth(auth_path, config['gateways'])  # Validate at startup as well as after rotation.
    limits = Limits(config.get('requests_per_minute', 1200))
    service = Service(config, db_path, now=now, write_interval=5 if write_interval is None else write_interval)
    app = Flask(__name__)
    app.json.ensure_ascii = False
    app.config.update(MAX_CONTENT_LENGTH=65536, PROPAGATE_EXCEPTIONS=False)

    def audit(event, **fields):
        AUDIT.info(encode({'event': event, 'ts': int(now()), **fields}))

    @app.errorhandler(APIError)
    def api_error(error):
        response = jsonify(ok=False, error=str(error))
        if error.code == 429:
            response.headers['Retry-After'] = request.environ.get('eink.retry_after', '60')
        return response, error.code

    @app.errorhandler(TemplateError)
    def template_error(error):
        return jsonify(ok=False, error=str(error)), 400

    @app.errorhandler(HTTPException)
    def http_error(error):
        return jsonify(ok=False, error=error.name.lower()), error.code

    @app.after_request
    def headers(response):
        response.headers['Cache-Control'] = 'private, no-store'
        response.headers['X-Content-Type-Options'] = 'nosniff'
        return response

    @app.before_request
    def cap():
        if not limits.global_allowed():
            raise APIError(429, 'request limit reached')
        g.screen_filters = {}
        g.brief = False
        if request.query_string and request.path != '/health':
            if request.method not in ('GET','HEAD') or request.endpoint not in ('displays','field_screens'):
                raise APIError(400, 'query parameters not supported')
            if not request.args or set(request.args)-{'gateway_id','site','brief'}:
                raise APIError(400, 'expected gateway_id or site')
            for key,items in request.args.lists():
                if len(items)!=1 or not items[0].strip() or len(items[0])>128 or items[0]!=items[0].strip():
                    raise APIError(400, 'expected one nonempty value per filter')
                if key=='brief':
                    if items[0] not in ('true','false','1','0'):
                        raise APIError(400,'brief must be true or false')
                    g.brief=items[0] in ('true','1')
                else:
                    g.screen_filters[key]=items[0]

    def require(expected):
        def decorator(func):
            @wraps(func)
            def handle(*args, **kwargs):
                ip = request.remote_addr or 'unknown'
                if ip in {'127.0.0.1', '::1'}:
                    ip = request.headers.get('X-Eink-Client-IP', ip)
                if not limits.check(ip):
                    request.environ['eink.retry_after'] = '300'
                    raise APIError(429, 'too many failed auth attempts')
                match = None
                parts = request.headers.get('Authorization', '').split()
                if len(parts) == 2 and parts[0].lower() == 'bearer' and re.fullmatch(r'[A-Za-z0-9_-]{43,128}', parts[1]):
                    token_hash = hashlib.sha256(parts[1].encode()).hexdigest()
                    # The small hash file is atomically replaced by token_admin.
                    # Each worker sees revocations on its next authenticated request.
                    try:
                        principals = load_auth(auth_path, config['gateways'])
                    except (OSError, ValueError, TypeError, AttributeError, KeyError):
                        raise APIError(503, 'authorization configuration unavailable') from None
                    for scope, gateway, stored in principals:
                        if hmac.compare_digest(stored, token_hash):
                            match = scope, gateway
                if match is None:
                    limits.check(ip, failure=True)
                    audit('auth_failure', scope='unknown', outcome=401)
                    raise APIError(401, 'unauthorized')
                scope, owner = match
                g.client = owner if scope == 'client' else None
                g.gateway = None if g.client is not None else owner
                if scope not in (expected if isinstance(expected, tuple) else (expected,)):
                    audit('auth_failure', scope=scope, outcome=403)
                    raise APIError(403, 'forbidden for this token scope')
                service.load_gateway_displays()
                return func(*args, **kwargs)
            return handle
        return decorator

    @app.get('/health')
    def health():
        return jsonify(ok=True)

    @app.get('/manage')
    def templates_admin():
        page = Path(__file__).with_name('templates_admin.html').read_text(encoding='utf-8')
        response = Response(page, mimetype='text/html')
        response.headers['Content-Security-Policy'] = (
            "default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; "
            "img-src blob:; connect-src 'self'; frame-ancestors 'none'; base-uri 'none'")
        return response

    from shared_layouts import register_shared
    register_shared(app, service, require, request_body, audit)
    from field_service import register_fields
    register_fields(app, service, require, request_body, audit)

    from weather_admin import register_weather_admin
    register_weather_admin(app, service, require, request_body, audit)

    def display_signal(status, ident):
        # A gateway can keep sending heartbeats without seeing the tag again.
        seen = status['last_seen']
        online = seen is not None and now() - seen <= 90
        sample = status['health'].get('displays', {}).get(ident, {}) if online else {}
        rssi = sample.get('ble_rssi')
        if rssi is not None and not -127 <= rssi < 0:
            rssi = None
        return dict(gateway_online=online, renderer=sample.get('renderer'), ble_rssi=rssi,
                    ble_rssi_at=sample.get('ble_rssi_at') if rssi is not None else None,
                    ble_rssi_source=sample.get('ble_rssi_source') if rssi is not None else None)

    @app.get('/v1/monitor/status')
    @require('monitor')
    def monitor_status():
        gateway = g.gateway
        with service.storage.transaction() as db:
            status = next(row for row in service.gateway_status(db) if row['gateway_id'] == gateway)
            online = status['last_seen'] is not None and now() - status['last_seen'] <= 90
            rows = {}
            for ident, info in service.displays.items():
                if info['gateway_id'] != gateway:
                    continue
                row = service.state(db, ident)['display']
                reported = status['health'].get('displays', {}).get(ident, {}) if online else {}
                rows[ident] = {key: row[key] for key in (
                    'applied_version', 'desired_version', 'in_sync', 'last_seen', 'battery_pct',
                    'battery_mv', 'partial_count_since_full')}
                rows[ident].update(display_signal(status, ident), last_error=reported.get('last_error'))
        return {'ok': True, 'gateway_id': gateway, 'site': status['site'], 'online': online,
                'last_seen': status['last_seen'], 'health': status['health'], 'displays': rows}

    @app.get('/v1/displays')
    @app.get('/v1/gateway/status')
    @require('muse')
    def displays():
        with service.storage.transaction() as db:
            rows = []
            for ident, info in service.displays.items():
                site=service.display_site(info)
                if service.matches_screen(g.screen_filters,info['gateway_id'],site):
                    if g.brief:
                        rows.append(dict(display_id=ident,gateway_id=info['gateway_id'],site=site))
                    else:
                        rows.append(dict(service.state(db,ident)['display'],site=site))
            if g.brief:
                return dict(ok=True,displays=rows)
            included={r['gateway_id'] for r in rows}
            gateways = [gw for gw in service.gateway_status(db)
                        if gw['gateway_id'] in included or service.matches_screen(g.screen_filters,gw['gateway_id'],gw['site'])]
            by_gateway = {gw['gateway_id']:gw for gw in gateways}
            for row in rows:
                row.update(display_signal(by_gateway[row['gateway_id']], row['display_id']))
        result = {'ok': True, 'displays': rows}
        if request.path.endswith('/status'):
            result['gateways'] = gateways
            result['stale_displays'] = [d['display_id'] for d in rows
                                        if not d['last_seen'] or now() - d['last_seen'] > 3600]
        return result

    @app.get('/v1/gateways/<gateway>/displays/<display_id>')
    @require('muse')
    def one_display(gateway,display_id):
        if gateway not in service.gateways:
            raise APIError(404,'unknown gateway')
        info=service.displays.get(display_id)
        with service.storage.transaction() as db:
            from field_service import target_for
            target=target_for(db,gateway,display_id,int(now()))
            if info and info['gateway_id']==gateway:
                row=dict(service.state(db,display_id)['display'],site=service.display_site(info))
                gw=next(x for x in service.gateway_status(db) if x['gateway_id']==gateway)
                row.update(display_signal(gw,display_id))
            elif target:
                row=dict(gateway_id=gateway,display_id=display_id,site=service.gateways[gateway]['site'],
                         width=target['width'],height={212:104,250:122,400:300}[target['width']],field_only=True)
            else:
                raise APIError(404,'unknown display')
            slots=target['slots'] if target else []
            return dict(ok=True,display=row,subscribed=bool(target),slots=slots,
                        fields=sorted({s['field'] for s in slots}),pending=target and target['pending'],
                        confirmed_at=target and target['confirmed_at'])

    @app.post('/v1/gateway/wake')
    @require('muse')
    def gateway_wake():
        body = request_body()
        gateway = body.get('gateway_id')
        seconds = body.get('duration_s', 600)
        if (set(body) - {'gateway_id', 'duration_s'} or not isinstance(gateway, str) or
                type(seconds) is not int or not 60 <= seconds <= 3600):
            raise APIError(400, 'expected gateway_id and a duration_s between 60 and 3600')
        result = service.wake_gateway(gateway, seconds)
        audit('gateway_wake', scope='muse', gateway_id=gateway, wake_until=result['wake_until'])
        return result

    @app.post('/v1/displays/get_state')
    @require('muse')
    def state():
        body = request_body()
        validate('get_state', body)
        service.recompute_overdue(body['display_id'])
        with service.storage.transaction() as db:
            result = service.state(db, body['display_id'])
            row = result['display']
            status = next(gw for gw in service.gateway_status(db) if gw['gateway_id']==row['gateway_id'])
            row.update(display_signal(status, row['display_id']))
            return result

    @app.post('/v1/displays/set_desired_content')
    @require('muse')
    def write():
        body = request_body()
        validate('set_desired_content', body)
        if body['template'] == 'm3_clock':
            for key, maximum in (('hour', 23), ('minute', 59)):
                value = body['fields'].get(key, 0)
                if type(value) is not int or not 0 <= value <= maximum:
                    raise APIError(400, f'invalid {key}')
        request.environ['eink.retry_after'] = '5'
        result = service.set_content(body, legacy=True)
        audit('content_write', scope='muse', display_id=body['display_id'], version=result['version'],
              refresh_mode=result['refresh_mode'], changed=result['changed'],
              idempotency_key_hash=digest(body['idempotency_key'].encode()) if body.get('idempotency_key') else None)
        return result

    @app.get('/v1/templates')
    @require('muse')
    def list_templates():
        with service.storage.transaction() as db:
            return {'ok': True, 'templates': service.templates(db)}

    @app.post('/v1/templates')
    @require('muse')
    def create_template():
        result = service.create_template(request_body())
        audit('template_create', scope='muse', template_id=result['id'])
        return result

    @app.post('/v1/templates/<ident>/preview')
    @require('muse')
    def preview_template(ident):
        return Response(service.preview_template(ident, request_body()), mimetype='image/png')

    @app.get('/v1/gateways/<gateway>/displays/<display_id>/vps-frame.png', defaults={'explicit_frame': True})
    @app.get('/v1/gateways/<gateway>/displays/<display_id>/preview.png')
    @require(('muse', 'client'))
    def display_preview_png(gateway, display_id, explicit_frame=False):
        if g.client is not None and (explicit_frame or f'{gateway}/{display_id}' not in g.client['preview']):
            raise APIError(403, 'preview not granted')
        from PIL import Image
        from templates import png as encode_png
        info = service.display(display_id, gateway)
        with service.storage.transaction() as db:
            frame, data = service.storage.latest(db, display_id, image=True)
            state = service.state(db, display_id)
            display_row = state['display']
            gw_row = next(row for row in service.gateway_status(db) if row['gateway_id'] == gateway)
            reported = gw_row['health'].get('displays', {}).get(display_id, {})
            snapshot = None if explicit_frame else local_snapshot.load(db, gateway, display_id, reported)
        stamp = now()
        def recent(ts):
            return ts is not None and 0 <= stamp - ts <= 90
        online = recent(gw_row['last_seen'])
        # A stale local renderer is still a reason to distrust old server frames.
        renderer_name = reported.get('renderer')
        sample = (display_row.get('clock', {}).get('telemetry') or {}).get('sampled_at')
        last_seen = max((v for v in (display_row['last_seen'], sample, reported.get('ble_rssi_at'))
                         if v is not None and v <= stamp), default=None)
        tag_online = online and recent(last_seen)
        local = renderer_name in ('local', 'protected')
        if local and not explicit_frame and not snapshot:
            return jsonify(ok=False, error='current local snapshot unavailable', renderer=renderer_name,
                           gateway_online=online, display_online=tag_online, last_seen=last_seen,
                           vps_frame_available=data is not None), 409
        if snapshot:
            meta, raw = snapshot
            planes = local_snapshot.layers(meta['width'],raw)
            if 'kind' in meta:
                from tag_preview import simulate
                simulated = simulate(meta,raw,planes,stamp)
            response = Response(encode_png(planes), mimetype='image/png')
            response.headers['X-Preview-Source'] = 'gateway_simulation' if 'kind' in meta else 'gateway_snapshot'
            if 'kind' in meta:
                response.headers['X-Simulated-Local-Time'] = simulated
                response.headers['X-Sampled-At'] = str(meta['sampled_at'])
                response.headers['X-Canvas-Kind'] = meta['kind']
            response.headers['X-Confirmed-At'] = str(meta['confirmed_at'])
            response.headers['X-Canvas-CRC32'] = str(meta['crc32'])
            response.headers['X-Canvas-Generation'] = str(meta['generation'])
            response.headers['X-In-Sync'] = 'true' if online and 'kind' not in meta else 'unknown'
        else:
            if frame is None or data is None:
                return jsonify(ok=False, error='preview unavailable: no server-rendered frame',
                               renderer=renderer_name), 409
            candidates = [(info['width'], info['height'])]
            if (info['width'], info['height']) in ((212, 104), (250, 122)):
                candidates.extend([(212, 104), (250, 122)])
            geometry = next(((w, h) for w, h in candidates if len(data) == 2 * ((w + 7) // 8) * h), None)
            if geometry is None:
                return jsonify(ok=False, error='preview unavailable: unexpected frame geometry',
                               renderer=renderer_name), 409
            w, h = geometry
            plane = ((w + 7) // 8) * h
            bw = Image.frombytes('1', (w, h), data[:plane])
            red = Image.frombytes('1', (w, h), data[plane:])
            response = Response(encode_png((bw, red)), mimetype='image/png')
            response.headers['X-Preview-Source'] = 'vps_frame'
            response.headers['X-Frame-Version'] = str(frame['version'])
            response.headers['X-Applied-Version'] = str(display_row['applied_version'])
            response.headers['X-In-Sync'] = 'true' if state['in_sync'] and not local else 'false'
        response.headers['X-Gateway-Online'] = 'true' if online else 'false'
        response.headers['X-Display-Online'] = 'true' if tag_online else 'false'
        response.headers['X-Last-Seen'] = '' if last_seen is None else str(last_seen)
        response.headers['Cache-Control'] = 'private, no-store'
        if renderer_name:
            response.headers['X-Renderer'] = renderer_name
        return response

    @app.post('/v1/gateways/<gateway>/displays/<display_id>/preview')
    @require('muse')
    def display_preview_dry_run(gateway, display_id):
        body = request_body()
        if set(body) - {'values', 'template_id'}:
            raise TemplateError('preview: expected optional template_id and values')
        info = service.display(display_id, gateway)
        ident = body.get('template_id')
        if ident is None:
            with service.storage.transaction() as db:
                ident = service.binding(db, display_id, info)['template_id']
        elif not isinstance(ident, str):
            raise TemplateError('template_id: expected a string')
        payload = {'display_id': display_id, 'values': body.get('values', {})}
        response = Response(service.preview_template(ident, payload, gateway=gateway), mimetype='image/png')
        response.headers['X-Preview-Source'] = 'dry_run'
        response.headers['X-Template-Id'] = ident
        return response

    @app.put('/v1/displays/<display_id>/template')
    @require('muse')
    def bind_template(display_id):
        body = request_body()
        if set(body) != {'template_id'}:
            raise TemplateError('expected template_id')
        result = service.bind_template(display_id, body['template_id'])
        audit('template_bind', scope='muse', display_id=display_id, template_id=result['template_id'])
        return result

    @app.post('/v1/displays/set_content')
    @require('muse')
    def set_content():
        body = request_body()
        result = service.set_content(body)
        audit('template_content', scope='muse', display_id=body['display_id'], version=result['version'])
        return result

    @app.post('/v1/dayplan')
    @app.post('/v1/dayplan/patch')
    @require('muse')
    def plan():
        patch = request.path.endswith('/patch')
        result = service.set_plan(request_body(), lambda body: validate('day_plan', body), patch=patch)
        audit('dayplan_patch' if patch else 'dayplan_write', scope='muse',
              site=result['site'], plan_date=result['plan_date'])
        return result

    @app.post('/v1/weather')
    @require('muse')
    def weather():
        body = request_body()
        validate('weather', body)
        result = service.set_weather(body)
        audit('weather_write', scope='muse', site=result['site'], date=result['date'], changed=result['changed'])
        return result

    @app.post('/v1/gateway/poll')
    @require('gateway')
    def poll():
        body = request_body()
        validate('poll', body)
        service.recompute_overdue(gateway=g.gateway)
        return service.poll(body, g.gateway)

    @app.post('/v1/gateway/clock')
    @require('gateway')
    def gateway_clock():
        return service.gateway_clock(request_body(), g.gateway)

    @app.post('/v1/clock/config')
    @require('muse')
    def clock_config():
        body = request_body()
        result = service.set_clock_config(body)
        audit('clock_config', scope='muse', display_id=body['display_id'])
        return result

    @app.get('/v1/clock/<display_id>')
    @require(('muse', 'monitor'))
    def clock_status(display_id):
        info = service.clock_display(display_id, g.gateway)
        with service.storage.transaction() as db:
            return service.clock_state(db, display_id, info)

    @app.post('/v1/gateway/heartbeat')
    @require('gateway')
    def heartbeat():
        body = request_body()
        counters = ('uptime_s', 'heap_free', 'psram_free', 'failed_polls')
        text_keys = ('reset_reason', 'night_mode')
        if (set(body) - {*counters, *text_keys, 'wifi_rssi', 'displays'} or
                any(type(body.get(key)) is not int or not 0 <= body[key] <= 2**32-1 for key in counters) or
                any(not isinstance(body.get(key), str) or len(body[key]) > 32 for key in text_keys) or
                type(body.get('wifi_rssi')) is not int or not -150 <= body['wifi_rssi'] <= 0):
            raise APIError(400, 'invalid gateway health')
        members = body.get('displays', {})
        if not isinstance(members, dict) or len(members) > 16:
            raise APIError(400, 'invalid gateway display health')
        for ident, item in members.items():
            info = service.display(ident, g.gateway)
            if (not isinstance(item, dict) or set(item) - {'last_error', 'ble_rssi', 'ble_rssi_at', 'ble_rssi_source', 'renderer', 'snapshot'} or
                    (item.get('snapshot') is not None and (item.get('renderer') != 'local' or
                     not local_snapshot.valid(item['snapshot'], info, now()))) or
                    item.get('renderer') not in (None, 'local', 'vps', 'protected') or
                    not isinstance(item.get('last_error'), str) or len(item['last_error']) > 64 or
                    item.get('ble_rssi_source') not in (None, 'connection', 'scan') or
                    (item.get('ble_rssi_at') is not None and
                     (type(item['ble_rssi_at']) is not int or not 0 < item['ble_rssi_at'] <= now()+300)) or
                    (item.get('ble_rssi') is not None and
                     (type(item['ble_rssi']) is not int or not -150 <= item['ble_rssi'] <= 0))):
                raise APIError(400, 'invalid display health')
        return service.gateway_heartbeat(g.gateway, body)

    @app.post('/v1/gateway/displays/<display_id>/snapshot')
    @require('gateway')
    def share_snapshot(display_id):
        service.display(display_id, g.gateway)
        if request.mimetype != 'application/octet-stream':
            raise APIError(400,'expected binary canvas')
        raw = request.get_data(cache=False)
        with service.storage.transaction(write=True) as db:
            return local_snapshot.accept(db, g.gateway, display_id, raw, now())

    @app.post('/v1/gateway/displays')
    @require('gateway')
    def register_display():
        body = request_body()
        display_id, kind = body.get('display_id'), body.get('kind')
        if (set(body) - {'display_id', 'kind', 'tag_clock'} or not isinstance(display_id, str) or
                not re.fullmatch(SLUG, display_id) or kind not in ('m3', 'xl3') or
                type(body.get('tag_clock', False)) is not bool or body.get('tag_clock') and kind != 'm3'):
            raise APIError(400, 'expected a display ID and kind m3 or xl3')
        result = service.register_gateway_display(display_id, kind, g.gateway, tag_clock=body.get('tag_clock', False))
        audit('gateway_register_display', scope='gateway', display_id=display_id, gateway_id=g.gateway)
        return result

    @app.post('/v1/gateway/displays/rename')
    @require('gateway')
    def rename_display():
        body = request_body()
        old, new = body.get('previous_id'), body.get('display_id')
        if (set(body) - {'previous_id', 'display_id', 'field_only'} or old == new or
                not all(isinstance(v, str) and re.fullmatch(SLUG, v) for v in (old, new)) or
                type(body.get('field_only', False)) is not bool):
            raise APIError(400, 'expected two distinct display IDs')
        result = service.rename_gateway_display(old, new, g.gateway, field_only=body.get('field_only', False))
        audit('gateway_rename_display', scope='gateway', display_id=new, gateway_id=g.gateway)
        return result

    @app.post('/v1/gateway/ack')
    @require('gateway')
    def ack():
        body = request_body()
        validate('ack', body)
        result = service.ack(body, g.gateway)
        audit('ack', scope='gateway', display_id=body['display_id'], version=result['applied_version'],
              refresh_mode=body.get('refresh_mode_used'), transfer_path=body.get('transfer_path'),
              panel_partial_count=body.get('partial_count_since_full'))
        return result

    @app.get('/v1/gateway/assetpack')
    @require('gateway')
    def assets():
        payload, tag = service.assets(g.gateway)
        response = Response(status=304) if request.if_none_match.contains(tag) else Response(payload, mimetype='application/json')
        response.set_etag(tag)
        return response

    @app.get('/v1/images/<display_id>/<int:version>')
    @require('gateway')
    def image(display_id, version):
        service.display(display_id, g.gateway)
        with service.storage.transaction() as db:
            frame, data = service.storage.latest(db, display_id, image=True)
        if frame is None or frame['version'] != version or data is None or (
                frame['expires_at'] is not None and frame['expires_at'] <= now()):
            raise APIError(404, 'stale or unknown version')
        response = Response(data, mimetype='application/octet-stream')
        response.headers['Accept-Ranges'] = 'bytes'
        response.headers['X-Image-Hash'] = frame['hash']
        try:
            return response.make_conditional(request, accept_ranges=True, complete_length=len(data))
        except HTTPException as error:
            if error.code != 416:
                raise
            invalid = jsonify(ok=False, error='range not satisfiable')
            invalid.headers['Content-Range'] = f'bytes */{len(data)}'
            return invalid, 416

    return app


def configure_audit():
    from logging.handlers import TimedRotatingFileHandler
    path = os.environ.get('EINK_AUDIT_LOG')
    handler = (TimedRotatingFileHandler(path, when='midnight', backupCount=30, utc=True, encoding='utf-8')
               if path else logging.StreamHandler())
    AUDIT.addHandler(handler)
    AUDIT.setLevel(logging.INFO)
    AUDIT.propagate = False


def start():
    configure_audit()
    return create_app()


if __name__ == '__main__':
    start().run(host='127.0.0.1', port=int(os.environ.get('PORT', '8765')))
