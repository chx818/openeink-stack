"""P2: per-segment subscriptions. Only the gateway knows local template pixels."""
from collections import defaultdict
import hashlib
import json
from pathlib import Path
import re
import unicodedata
import zlib

from flask import g
from service import APIError
from storage import encode

METRICS = zlib.decompress(Path(__file__).with_name('field_widths.bin').read_bytes())
if len(METRICS) != 131072:
    raise RuntimeError('invalid field font data')
FONT_ID = hashlib.sha256(METRICS).hexdigest()[:16]
NAME = re.compile('[a-z0-9][a-z0-9_-]{0,63}')
SIZES = (12,16,24,32,36,48,64)


def check(cond, message='invalid field request'):
    if not cond:
        raise APIError(400, message)


def name(key):
    return isinstance(key, str) and NAME.fullmatch(key) is not None


def sha(text):
    return hashlib.sha256(text.encode()).hexdigest()[:16]


def normalize_text(value):
    return unicodedata.normalize('NFC', value) if isinstance(value, str) else value


def has_forbidden_char(value):
    return any(ord(c) < 32 or ord(c) == 127 or unicodedata.category(c) in ('Cc', 'Cs', 'Zl', 'Zp') for c in value)


def clean_purpose(purpose):
    check(isinstance(purpose, str), 'invalid purpose')
    text = normalize_text(purpose).strip()
    check(0 < len(text) <= 120 and not has_forbidden_char(text), 'invalid purpose')
    return text


def advances(value, size):
    value = normalize_text(value)
    base = 12 if size % 16 else 16
    start = 0 if base == 12 else 65536
    widths = [METRICS[start+ord(c)] * (size//base) if ord(c)<65536 else 0 for c in value]
    return sum(widths), ''.join(dict.fromkeys(c for c,w in zip(value,widths) if not w))


def targets(db, now=None):
    # Read-only views must reflect expiry even before a gateway polls.
    expired=set() if now is None else {r[0] for r in db.execute(
        'SELECT id FROM field_overlay WHERE expires<=?',(now,))}
    for gw,display,width,slots,pending,confirmed in db.execute(
            'SELECT * FROM field_target ORDER BY gateway,display'):
        slots=json.loads(slots)
        pending=pending or any(s['field'] in expired for s in slots)
        yield dict(gateway_id=gw, display_id=display, width=width, slots=slots,
                   pending=bool(pending), confirmed_at=confirmed)


def target_for(db,gateway,display,now):
    row=db.execute('SELECT width,slots,pending,confirmed FROM field_target WHERE gateway=? AND display=?',
                   (gateway,display)).fetchone()
    if row is None:
        return None
    width,slots,pending,confirmed=row
    slots=json.loads(slots)
    expired={r[0] for r in db.execute('SELECT id FROM field_overlay WHERE expires<=?',(now,))}
    return dict(gateway_id=gateway,display_id=display,width=width,slots=slots,
                pending=bool(pending or any(s['field'] in expired for s in slots)),confirmed_at=confirmed)


def inventory(db, now):
    overlays = {key: dict(value=value, expires_at=expires) for key,value,expires in
                db.execute('SELECT id,value,expires FROM field_overlay WHERE expires>?',(now,))}
    bindings=defaultdict(list)
    for target in targets(db):
        for slot in target['slots']:
            bindings[slot['field']].append({**slot, 'gateway_id':target['gateway_id'],
                'display_id':target['display_id'], 'width':target['width']})
    result={}
    for ident,purpose,group,maximum,value,version,writable in db.execute('SELECT * FROM text_field ORDER BY id'):
        slots=bindings[ident]
        constraints=[(s['gateway_id'],s['display_id'],s['size'],s['limit'],s['max_chars']) for s in slots]
        cap=sha(encode([ident,purpose,maximum,writable,FONT_ID,sorted(constraints)]))
        chars=min([maximum]+[min(s['max_chars'],2*s['limit']//s['size']) for s in slots])
        result[ident]=dict(field_id=ident, purpose=purpose, group_id=group, max_chars=maximum,
            value=value, version=version, writable=bool(writable), capability=cap,
            effective_max_chars=chars, han_capacity=min([chars]+[s['limit']//s['size'] for s in slots]),
            slots=slots)
        if ident in overlays:
            result[ident]['overlay']=overlays[ident]
    return result


def issues(field,value):
    ident=field['field_id']
    if not isinstance(value,str):
        return [dict(field_id=ident,reason='expected single-line text')]
    value=normalize_text(value)
    if has_forbidden_char(value):
        return [dict(field_id=ident,reason='expected single-line text')]
    errors=[]
    if len(value)>field['max_chars'] or len(value.encode())>256:
        errors.append(dict(field_id=ident,reason='field_length',max_chars=field['max_chars'],
                           actual_chars=len(value),max_bytes=256))
    for s in field['slots']:
        px,missing=advances(value,s['size'])
        if px>s['limit'] or missing or len(value)>s['max_chars']:
            errors.append(dict(field_id=ident,reason='slot_limit',line=s['line'],part=s['part'],
                display_id=s['display_id'],gateway_id=s['gateway_id'],actual_px=px,allowed_px=s['limit'],
                overflow_px=max(0,px-s['limit']),missing=missing,max_chars=s['max_chars'],actual_chars=len(value)))
    return errors


def parse_slots(body):
    width=body.get('width')
    slots=body.get('slots')
    check(type(width) is int and width in (212,250,400) and isinstance(slots,list) and len(slots)<=64)
    positions=set()
    lines={}
    seen={}
    clean=[]
    for slot in slots:
        check(isinstance(slot,dict) and set(slot)=={'field','line','part','limit','size','max_chars','hash'})
        field=slot['field']
        check(name(field) and isinstance(slot['hash'],str) and re.fullmatch('[a-f0-9]{16}',slot['hash']))
        check(all(type(slot[k]) is int for k in ('line','part','size','limit','max_chars')))
        index=slot['line'],slot['part']
        check(1<=index[0]<=128 and 1<=index[1]<=16 and index not in positions)
        positions.add(index)
        check(slot['size'] in SIZES and slot['size']//2<=slot['limit']<=width and 1<=slot['max_chars']<=80)
        size,total=lines.get(index[0],(slot['size'],0))
        check(size==slot['size'] and total+slot['limit']<=width,'row budget exceeded')
        lines[index[0]]=size,total+slot['limit']
        seen[index]=slot['hash']
        clean.append({k:v for k,v in slot.items() if k!='hash'})
    return sorted(clean,key=lambda s:(s['line'],s['part'])),seen


def register_fields(app, service, require, request_body, audit):
    def allowed(key,write=False):
        return (g.client is None or key in g.client['write']
                or (not write and key in g.client['read']))

    def visible_target(target):
        if g.client is None:
            return target
        slots=[s for s in target['slots'] if allowed(s['field'])]
        return dict(target,slots=slots) if slots else None

    @app.get('/v1/fields')
    @require(('muse','client'))
    def list_fields():
        with service.storage.transaction() as db:
            fields=inventory(db,service.now())
            return dict(ok=True,fields=[f for f in fields.values() if f['writable'] and allowed(f['field_id'],True)])

    @app.get('/v1/fields/manage')
    @require('muse')
    def field_management():
        with service.storage.transaction() as db:
            now=int(service.now())
            return dict(ok=True,fields=list(inventory(db,now).values()),targets=list(targets(db,now)),
                        groups=[r[0] for r in db.execute('SELECT id FROM field_group ORDER BY id')])

    @app.get('/v1/fields/screens')
    @require(('muse','client'))
    def field_screens():
        with service.storage.transaction() as db:
            now=int(service.now())
            result=[]
            for target in targets(db,now):
                gateway=target['gateway_id']
                if gateway not in service.gateways:
                    continue
                info=service.displays.get(target['display_id'],{})
                site=service.display_site(info) if info.get('gateway_id')==gateway else service.gateways[gateway]['site']
                if not service.matches_screen(g.screen_filters,gateway,site):
                    continue
                target['site']=site
                view=visible_target(target)
                if view and g.brief:
                    result.append(dict(gateway_id=gateway,display_id=target['display_id'],site=site))
                elif view:
                    result.append(dict(view,fields=sorted({s['field'] for s in view['slots']})))
            return dict(ok=True,screens=result)

    @app.get('/v1/fields/<ident>/capacity')
    @app.post('/v1/fields/<ident>/capacity')
    @require(('muse','client'))
    def field_capacity(ident):
        from flask import request
        if not allowed(ident):
            raise APIError(403,'field not granted')
        with service.storage.transaction() as db:
            field=inventory(db,service.now()).get(ident)
        if not field:
            raise APIError(404,'unknown field')
        result={key:field[key] for key in ('field_id','purpose','capability','version','max_chars',
                                          'effective_max_chars','han_capacity')}
        result.update(ok=True,subscribed=bool(field['slots']),slots=[],
                      writable=field['writable'] and allowed(ident,True))
        sample=None
        if request.method=='POST':
            body=request_body()
            check(isinstance(body,dict) and set(body)=={'value'} and isinstance(body['value'],str))
            sample=normalize_text(body['value'])
            check(len(sample)<=1024 and not has_forbidden_char(sample),'expected single-line text')
            result['errors']=issues(field,sample)
            result.update(fits=not result['errors'],actual_chars=len(sample))
        for slot in field['slots']:
            row={k:slot[k] for k in ('gateway_id','display_id','line','part','size','limit','max_chars')}
            cap=min(field['max_chars'],slot['max_chars'])
            row.update(han_capacity=min(cap,slot['limit']//slot['size']),
                       effective_max_chars=min(cap,2*slot['limit']//slot['size']))
            if sample is not None:
                px,missing=advances(sample,slot['size'])
                row.update(actual_px=px,remaining_px=slot['limit']-px,missing=missing)
            result['slots'].append(row)
        return result

    @app.get('/v1/fields/<ident>')
    @require(('muse','client'))
    def field_detail(ident):
        if not allowed(ident):
            raise APIError(403,'field not granted')
        with service.storage.transaction() as db:
            item=inventory(db,service.now()).get(ident)
            if not item:
                raise APIError(404,'unknown field')
            item['writable']=item['writable'] and allowed(ident,True)
            return dict(ok=True,field=item)

    @app.put('/v1/fields/<ident>')
    @require('muse')
    def define_field(ident):
        return define(ident,request_body())

    def define(ident,body):
        check(name(ident) and set(body)<={'purpose','group_id','max_chars','value','writable'})
        purpose=clean_purpose(body.get('purpose'))
        group=body.get('group_id')
        if group=='':
            group=None
        maximum=body.get('max_chars',80)
        writable=body.get('writable',True)
        check(group is None or name(group))
        check(type(maximum) is int and 1<=maximum<=80 and type(writable) is bool)
        with service.storage.transaction(write=True) as db:
            old=inventory(db,service.now()).get(ident)
            if old and 'value' in body:
                raise APIError(409,'field already exists, use PATCH for values')
            raw_value=old['value'] if old else body.get('value','')
            value=normalize_text(raw_value)
            spec=dict(field_id=ident,max_chars=maximum,slots=old['slots'] if old else [])
            errors=issues(spec,value)
            if old and 'overlay' in old:
                errors+=issues(spec,old['overlay']['value'])
            if errors:
                return dict(ok=False,error='field limits',errors=errors),422
            if group:
                db.execute('INSERT OR IGNORE INTO field_group VALUES (?)',(group,))
            db.execute('INSERT OR REPLACE INTO text_field VALUES (?,?,?,?,?,?,?)',
                       (ident,purpose,group,maximum,value,old['version'] if old else 1,int(writable)))
            return dict(ok=True,field=inventory(db,service.now())[ident])

    @app.delete('/v1/fields/<ident>')
    @require('muse')
    def delete_field(ident):
        check(name(ident))
        with service.storage.transaction(write=True) as db:
            info=inventory(db,service.now()).get(ident)
            if not info:
                raise APIError(404,'unknown field')
            if info['slots']:
                return dict(ok=False,error='field still subscribed',subscriptions=len(info['slots']),
                            slots=info['slots']),409
            db.execute('DELETE FROM field_overlay WHERE id=?',(ident,))
            db.execute('DELETE FROM text_field WHERE id=?',(ident,))
        audit('field_delete',scope='muse',field_id=ident)
        return dict(ok=True,deleted=ident)

    @app.patch('/v1/fields')
    @require(('muse','client'))
    def patch_fields():
        return patch(request_body())

    @app.delete('/v1/fields/<ident>/overlay')
    @require(('muse','client'))
    def clear_overlay(ident):
        check(name(ident))
        with service.storage.transaction(write=True) as db:
            field=inventory(db,service.now()).get(ident)
            if not allowed(ident,True) or not field or not field['writable']:
                raise APIError(403,'unknown or read-only field')
            db.execute('DELETE FROM field_overlay WHERE id=?',(ident,))
            changed='overlay' in field
            affected=set()
            if changed and field['overlay']['value']!=field['value']:
                affected={(s['gateway_id'],s['display_id']) for s in field['slots']}
                db.executemany('UPDATE field_target SET pending=1 WHERE gateway=? AND display=?',sorted(affected))
        return dict(ok=True,cleared=changed,queued=len(affected))

    def patch(body):
        values=body.get('values')
        caps=body.get('capabilities',{})
        ttl=body.get('ttl_seconds')
        if 'ttl_seconds' in body:
            check(type(ttl) is int and 1<=ttl<=604800,'ttl_seconds must be an integer from 1 to 604800')
        versions=body.get('if_versions',{})
        check(set(body)<={'values','capabilities','ttl_seconds','if_versions'} and isinstance(values,dict) and 0<len(values)<=128
              and isinstance(caps,dict) and set(caps)<=set(values))
        check(isinstance(versions,dict) and set(versions)<=set(values)
              and all(type(v) is int and v>0 for v in versions.values())
              and not (ttl is not None and 'if_versions' in body),
              'if_versions requires positive base versions and no ttl_seconds')
        with service.storage.transaction(write=True) as db:
            now=int(service.now())
            fields=inventory(db,now)
            if any(not allowed(key,True) or key not in fields or not fields[key]['writable'] for key in values):
                raise APIError(403,'unknown or read-only field')
            stale=[fields[k] for k,v in caps.items() if fields[k]['capability']!=v]
            if stale:
                return dict(ok=False,error='capabilities changed',fields=stale),409
            conflicts={k:fields[k]['version'] for k,v in versions.items() if fields[k]['version']!=v}
            if conflicts:
                return dict(ok=False,error='field versions changed',versions=conflicts),409
            errors=[err for k,v in values.items() for err in issues(fields[k],v)]
            if errors:
                return dict(ok=False,error='field limits',errors=errors),422
            normalized={k:normalize_text(v) for k,v in values.items()}
            affected=set()
            changed=[]
            for key,value in normalized.items():
                field=fields[key]
                visible=field.get('overlay',field)['value']
                if ttl is not None:
                    if field.get('overlay')==dict(value=value,expires_at=now+ttl):
                        continue
                    db.execute('INSERT OR REPLACE INTO field_overlay VALUES (?,?,?)',(key,value,now+ttl))
                    repaint=value!=visible
                else:
                    if field['value']==value:
                        continue
                    db.execute('UPDATE text_field SET value=?,version=version+1 WHERE id=?',(value,key))
                    repaint='overlay' not in field
                changed.append(key)
                if repaint:
                    affected.update((s['gateway_id'],s['display_id']) for s in field['slots'])
            db.executemany('UPDATE field_target SET pending=1 WHERE gateway=? AND display=?',sorted(affected))
        if changed:
            audit('field_overlay' if ttl else 'field_patch',count=len(changed),queued=len(affected))
        result=dict(ok=True,changed=changed,queued=len(affected),
                    versions={k:fields[k]['version']+int(not ttl and k in changed) for k in values})
        if ttl:
            result['expires_at']=now+ttl
        return result

    # Gateway tokens keep their original scope. Only an explicitly designated
    # gateway can operate the shared directory from its LAN administration UI.
    @app.post('/v1/gateway/field-admin')
    @require('gateway')
    def gateway_directory():
        if service.gateways[g.gateway].get('field_admin') is not True:
            raise APIError(403,'field administration disabled')
        body=request_body()
        op=body.get('op')
        if op=='list':
            offset=body.get('offset',0)
            check(type(offset) is int and offset>=0)
            with service.storage.transaction() as db:
                items=list(inventory(db,service.now()).values())
            page=[]
            for f in items[offset:offset+4]:
                page.append({k:v for k,v in f.items() if k!='slots'} | {'subscriptions':len(f['slots'])})
            end=offset+len(page)
            return dict(ok=True,fields=page,next=end if end<len(items) else None)
        if op in ('create','create_many'):
            entries=[body] if op=='create' else body.get('fields')
            check(isinstance(entries,list) and 1<=len(entries)<=64)
            pending={}
            for entry in entries:
                check(isinstance(entry,dict))
                key=entry.get('field_id')
                purpose=clean_purpose(entry.get('purpose'))
                limit=entry.get('max_chars')
                check(name(key))
                check(type(limit) is int and 1<=limit<=80)
                value=normalize_text(entry.get('value',''))
                errs=issues(dict(field_id=key,max_chars=limit,slots=[]),value)
                if errs:
                    return dict(ok=False,error='field limits',errors=errs),422
                if key in pending:
                    return dict(ok=False,error='duplicate field',conflicts=[key]),409
                pending[key]=(key,purpose,None,limit,value,1,1)
            with service.storage.transaction(write=True) as db:
                conflicts=sorted(pending.keys() & inventory(db,service.now()).keys())
                if conflicts:
                    return dict(ok=False,error='field already exists',conflicts=conflicts),409
                db.executemany('INSERT INTO text_field VALUES (?,?,?,?,?,?,?)',pending.values())
            audit('field_create',gateway=g.gateway,count=len(pending))
            return dict(ok=True,created=list(pending))
        key=body.get('field_id')
        check(name(key))
        if op=='purpose':
            purpose=clean_purpose(body.get('purpose'))
            with service.storage.transaction(write=True) as db:
                info=inventory(db,service.now()).get(key)
                if not info or info['capability']!=body.get('capability'):
                    raise APIError(409,'field changed')
                if not info['writable']:
                    raise APIError(403,'field is read-only')
                db.execute('UPDATE text_field SET purpose=? WHERE id=?',(purpose,key))
            return dict(ok=True)
        if op=='update':
            check(isinstance(body.get('capability'),str))
            return patch(dict(values={key:body.get('value')},capabilities={key:body['capability']}))
        raise APIError(400,'unknown field operation')

    @app.get('/v1/gateways/<gateway>/displays/<display>/surface')
    @require(('muse','client'))
    def field_surface(gateway,display):
        with service.storage.transaction() as db:
            row=target_for(db,gateway,display,int(service.now()))
        if row is not None:
            row=visible_target(row)
        if row is not None:
            return dict(ok=True,subscribed=True,**row)
        if g.client is not None:
            raise APIError(403,'no visible subscription')
        service.display(display,gateway)
        return dict(ok=True,subscribed=False,slots=[])

    @app.post('/v1/gateway/fields')
    @require('gateway')
    def sync_fields():
        body=request_body()
        display=body.get('display_id')
        check(name(display) and set(body)<={'display_id','width','slots','field_only'})
        field_only=body.get('field_only',False)
        check(type(field_only) is bool)
        # A subscription is keyed by (authenticated gateway, local display ID).
        # Field-only clients never register a display or acquire frame access.
        info=None if field_only else service.display(display,g.gateway)
        slots,seen=parse_slots(body)
        width=body['width']
        check(not info or not slots or (width==400)==(info['width']==400),'unexpected display geometry')
        with service.storage.transaction(write=True) as db:
            where=(g.gateway,display)
            if not slots:
                db.execute('DELETE FROM field_target WHERE gateway=? AND display=?',where)
                return dict(ok=True,values={})
            if field_only and not db.execute('SELECT 1 FROM field_target WHERE gateway=? AND display=?',where).fetchone():
                check(db.execute('SELECT COUNT(*) FROM field_target WHERE gateway=?',(g.gateway,)).fetchone()[0]<16,
                      'gateway subscription limit reached')
            now=int(service.now())
            # Only expire on a real subscription poll, never during preview reads.
            expired={r[0] for r in db.execute('SELECT id FROM field_overlay WHERE expires<=?',(now,))}
            if expired:
                db.execute('DELETE FROM field_overlay WHERE expires<=?',(now,))
                affected=[(t['gateway_id'],t['display_id']) for t in targets(db)
                          if any(s['field'] in expired for s in t['slots'])]
                db.executemany('UPDATE field_target SET pending=1 WHERE gateway=? AND display=?',affected)
            fields=inventory(db,now)
            if any(s['field'] not in fields for s in slots):
                raise APIError(404,'create fields before binding')
            values={}
            errors=[]
            for s in slots:
                key=s['field']
                field=fields[key]
                spec={**field,'slots':[{**s,'display_id':display,'gateway_id':g.gateway}]}
                value=normalize_text(field['value'])
                errors+=issues(spec,value)
                if 'overlay' in field:
                    temporary=field['overlay']['value']
                    if temporary!=value:
                        errors+=issues(spec,temporary)
                    value=temporary
                if seen[s['line'],s['part']]!=sha(value):
                    values[key]=value
            if errors:
                return dict(ok=False,error='field limits',errors=errors),422
            # Each submission describes the entire current binding. Never replay
            # an older payload from the queue, including after an offline rebind.
            state=encode(slots)
            previous=db.execute('SELECT width,slots,pending,confirmed FROM field_target WHERE gateway=? AND display=?',where).fetchone()
            pending=int(bool(values))
            if previous is None or previous[:3]!=(width,state,pending):
                same_binding=previous is not None and previous[:2]==(width,state)
                confirmed=(previous[3] if same_binding else None) if pending else now
                db.execute('INSERT OR REPLACE INTO field_target VALUES (?,?,?,?,?,?)',
                           (*where,width,state,pending,confirmed))
            return dict(ok=True,values=values)
