"""Per-gateway QWeather configuration over the existing authenticated HTTPS API."""
import json
import re

from flask import g
from service import APIError
from storage import encode


def valid(pattern, value):
    return isinstance(value, str) and re.fullmatch(pattern, value)


def settings(body, gateway, old, targets):
    mode = body.get('mode')
    if mode == 'off':
        return {'mode': 'off', 'gateway': gateway}
    if mode not in ('key', 'jwt'):
        raise APIError(400, '请选择 Key 或 JWT')
    if targets is not None and (not isinstance(body.get('id'), str) or body['id'] not in targets):
        raise APIError(400, '请先在目标网关上启用2.13 寸经典时钟')
    host = body.get('host')
    if not (isinstance(host, str) and len(host) <= 120 and
            valid(r'(?:[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?\.)+qweatherapi\.com', host)):
        raise APIError(400, '专属 API Host 格式错误')
    for k, limit in (('lat', 9000), ('lon', 18000)):
        if type(body.get(k)) is not int or abs(body[k]) > limit:
            raise APIError(400, '经纬度无效')
    value = {k: body[k] for k in ('host', 'lat', 'lon', 'mode')}
    if targets is not None:
        value['id'] = body['id']
    value['gateway'] = gateway
    secret = body.get('secret', '')
    if secret == '':
        if old.get('mode') != mode or old.get('host') != host:
            raise APIError(400, '首次设置、更换 Host 或切换认证时请填写新凭据')
        secret = old.get('secret')
    if mode == 'jwt':
        if not valid(r'Q[A-Za-z0-9]{9}', body.get('iss')) or not all(
                valid(r'[A-Za-z0-9_-]{1,32}', body.get(k)) for k in ('kid','sub')):
            raise APIError(400, '请检查开发者、项目和凭据 ID')
        value.update({k: body[k] for k in ('iss','kid','sub')})
    if not valid(r'[0-9a-fA-F]{64}' if mode == 'jwt' else r'[A-Za-z0-9_-]{8,128}', secret):
        raise APIError(400, '凭据格式无效')
    value['secret'] = secret
    return value


def check_schedule(plan):
    if (not isinstance(plan,dict) or
            set(plan) != {'current','daily','alerts','start','end','mode','floor'} or
            plan['mode'] not in ('normal','manual','pause','slow') or
            any(type(plan[k]) is not int or not 1 <= plan[k] <= 1440
                for k in ('current','daily','alerts','floor')) or
            any(type(plan[k]) is not int or not 0 <= plan[k] < 1440 for k in ('start','end')) or
            (plan['mode'] in ('pause','slow') and plan['start']==plan['end'])):
        raise APIError(400,'间隔应为 1 至 1440 分钟，闲时起止时间不能相同')


def check_report(body):
    base = {'revision','result','mode','display','targets','ready','observed','stale','codes'}
    if body.get('scope') == 'gateway':
        base = (base - {'display', 'targets'}) | {'scope'}
    extra = {'schedule','plan_revision','idle_hours','ticket','manual','manual_at'}
    if (set(body) not in (base,base | extra) or
            any(type(body[k]) is not int or not 0 <= body[k] < 2**32 for k in ('revision','observed')) or
            body['result'] not in ('idle','saved','rejected','local') or
            body['mode'] not in ('off','key','jwt','invalid') or
            not all(type(body[k]) is bool for k in ('ready','stale')) or
            not isinstance(body.get('targets', []),list) or len(body.get('targets', [])) > 16 or
            not all(valid(r'[A-Za-z0-9_-]{1,64}',x) for x in body.get('targets', [])) or
            not valid(r'[A-Za-z0-9_-]{0,64}',body.get('display', '')) or
            not isinstance(body['codes'],list) or len(body['codes']) not in (0,3) or
            any(type(c) is not int or not -999 <= c <= 599 for c in body['codes'])):
        raise APIError(400,'invalid weather status')
    if 'schedule' in body:
        check_schedule(body['schedule'])
        if (type(body['idle_hours']) is not bool or
                body['manual'] not in ('idle','queued','running','failed','success','blocked','unknown') or
                any(type(body[k]) is not int or not 0 <= body[k] < 2**32
                    for k in ('plan_revision','ticket','manual_at'))):
            raise APIError(400,'invalid schedule status')


def register_weather_admin(app, service, require, request_body, audit):
    @app.post('/v1/gateway/qweather')
    @require('gateway')
    def weather_sync():
        report = request_body()
        check_report(report)
        for target in report.get('targets', []):
            service.display(target, g.gateway)
        with service.storage.transaction(write=True) as db:
            row = db.execute('SELECT revision,settings FROM weather_gateway WHERE gateway=?',
                             (g.gateway,)).fetchone()
            revision, saved = row or (0, None)
            revision = max(revision, report['revision'])
            db.execute('INSERT OR REPLACE INTO weather_gateway VALUES (?,?,?,?,?)',
                       (g.gateway, int(service.now()), encode(report), revision, saved))
            controls = {}
            if 'schedule' in report:
                version, plan, ticket = db.execute(
                    'SELECT version,plan,ticket FROM weather_control WHERE gateway=?',
                    (g.gateway,)).fetchone() or (0,None,0)
                if version > report['plan_revision'] and plan:
                    controls.update(plan_revision=version,schedule=json.loads(plan))
                if (ticket > report['ticket'] and service.now() < ticket+300 and
                        report['revision']==revision):
                    controls['refresh']=ticket
        # Send secrets exclusively to the owning gateway and only for an unseen revision.
        config = json.loads(saved) if saved and revision > report['revision'] else None
        if config and report.get('scope') == 'gateway':
            config.pop('id', None)
        return {'ok': True, 'gateway': g.gateway, 'revision':revision, 'settings':config, **controls}

    @app.get('/v1/admin/qweather')
    @require('muse')
    def weather_list():
        with service.storage.transaction() as db:
            rows = {row[0]:row[1:] for row in db.execute(
                'SELECT gateway,seen,report,revision,settings FROM weather_gateway')}
            controls = {row[0]:row[1:] for row in db.execute(
                'SELECT gateway,version,plan,ticket FROM weather_control')}
        data = []
        for gw in service.gateways:
            if gw not in rows:
                data.append({'gateway':gw,'supported':False})
                continue
            seen, report, revision, saved = rows[gw]
            status = json.loads(report)
            version, plan, ticket = controls.get(gw,(0,None,0))
            waiting = version > status.get('plan_revision',0)
            sent = ticket > status.get('ticket',0)
            config = json.loads(saved) if saved else {}
            if status.get('scope') == 'gateway':
                config.pop('id', None)
            if config.pop('secret', None):
                config['credential'] = '••••••••'
            data.append({'gateway':gw,'supported':True,'online':service.now()-seen<=150,
                         'plan_pending':waiting,'plan_revision':max(version,status.get('plan_revision',0)),
                         'schedule':json.loads(plan) if waiting and plan else status.get('schedule'),
                         'refresh_pending':sent and service.now()<ticket+300,
                         'refresh_expired':sent and service.now()>=ticket+300,
                         'seen':seen,'status':status,'revision':revision,'config':config,
                         'pending':bool(saved and revision > status['revision'])})
        return {'ok':True,'gateways':data}

    @app.put('/v1/admin/qweather/<gateway>/schedule')
    @app.post('/v1/admin/qweather/<gateway>/refresh')
    @require('muse')
    def weather_control(gateway):
        from flask import request
        if gateway not in service.gateways:
            raise APIError(404,'unknown gateway')
        with service.storage.transaction(write=True) as db:
            row = db.execute('SELECT seen,report,revision FROM weather_gateway WHERE gateway=?',
                             (gateway,)).fetchone()
            status = json.loads(row[1]) if row else {}
            if 'schedule' not in status:
                raise APIError(409,'网关尚未支持天气调频')
            version, plan, ticket = db.execute(
                'SELECT version,plan,ticket FROM weather_control WHERE gateway=?',
                (gateway,)).fetchone() or (0,None,0)
            if request.method=='PUT':
                body=request_body()
                check_schedule(body.get('schedule'))
                version=max(status['plan_revision'],version)
                if type(body.get('plan_revision')) is not int or body['plan_revision']!=version:
                    raise APIError(409,'频率已变更，请重新读取')
                version+=1
                plan=encode(body['schedule'])
            else:
                now=int(service.now())
                if (now-row[0]>150 or status['mode'] not in ('key','jwt') or
                        status['revision']!=row[2] or
                        ('targets' in status and status['display'] not in status['targets'])):
                    raise APIError(409,'请确认网关在线、天气已启用且配置已同步')
                if status['manual'] not in ('queued','running') and (
                        ticket<=status['ticket'] or now>=ticket+300):
                    ticket=max(now,status['ticket']+1)
            db.execute('INSERT OR REPLACE INTO weather_control VALUES (?,?,?,?)',
                       (gateway,version,plan,ticket))
        return {'ok':True,'plan_revision':version,'ticket':ticket}

    @app.put('/v1/admin/qweather/<gateway>')
    @require('muse')
    def weather_save(gateway):
        body = request_body()
        if gateway not in service.gateways:
            raise APIError(404,'unknown gateway')
        with service.storage.transaction(write=True) as db:
            row = db.execute('SELECT report,revision,settings FROM weather_gateway WHERE gateway=?',
                             (gateway,)).fetchone()
            if not row:
                raise APIError(409,'此网关尚未接入天气管理')
            status, revision, old = json.loads(row[0]), row[1], json.loads(row[2]) if row[2] else {}
            if type(body.get('revision')) is not int or body['revision'] != revision:
                raise APIError(409,'配置已更新，请刷新后再保存')
            value = settings(body, gateway, old, status.get('targets'))
            revision += 1
            db.execute('UPDATE weather_gateway SET revision=?, settings=? WHERE gateway=?',
                       (revision, encode(value), gateway))
        audit('weather_config', scope='muse', gateway=gateway, revision=revision)
        return {'ok':True, 'revision':revision}
