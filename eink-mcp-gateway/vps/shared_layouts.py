"""Opt-in exchange of immutable gateway layouts. No display or subscription writes."""
import hashlib
import re

from flask import g
from service import APIError
from storage import encode

HEIGHT = {212: 104, 250: 122, 400: 300}


def check(ok):
    if not ok:
        raise APIError(400, 'invalid shared layout request')


def layout_text(cfg, width):
    """Accept only portable template data. Strip live field samples before storage."""
    check(isinstance(cfg, dict) and cfg.get('width') == width)

    def parts(items):
        check(isinstance(items, list) and len(items) <= 16)
        for seg in items:
            check(isinstance(seg, dict) and set(seg) <= {
                'text','gap','limit','field','max_chars','auto','bold','font'})
            check(isinstance(seg.get('text'), str) and seg.get('font') in (None,'din','round'))
            check(all(type(v) in (int,bool) for k,v in seg.items() if k not in ('field','text','font')))
            check(type(seg.get('gap')) is int and type(seg.get('limit')) is int)
            if 'field' in seg:
                check(isinstance(seg['field'], str) and re.fullmatch('[a-z0-9][a-z0-9_.-]{0,63}',seg['field']))
                check(type(seg.get('max_chars')) is int and 1 <= seg['max_chars'] <= 80)
                seg['text']=''

    if 'rows' in cfg:
        check(width != 400 and set(cfg)=={'width','rows'} and isinstance(cfg['rows'],list) and len(cfg['rows'])==5)
        for row in cfg['rows']:
            if row is not None and not (type(row) is int and row in (0,1,2)):
                parts(row)
    else:
        check(set(cfg)=={'width','height','elements'} and cfg['height']==HEIGHT[width])
        check(isinstance(cfg['elements'],list) and len(cfg['elements'])<=128)
        for item in cfg['elements']:
            check(isinstance(item,dict))
            if 'widget' in item:
                w=item['widget']
                check(width!=400 and set(item)=={'widget'} and isinstance(w,list) and len(w)==8
                      and all(type(v) is int and 0<=v<=255 for v in w))
                continue
            check(set(item)<={'x','y','w','size','red','shape','inv','r','stroke','dither','pct',
                              'field','cw','rh','date','rules','lunar','parts'})
            check(all(type(item.get(k)) is int for k in ('x','y','w','size')) and type(item.get('red')) is bool)
            check(0<=item['x']<width and 0<item['w']<=width-item['x'] and 0<=item['y']<HEIGHT[width])
            check(all(type(v) in (int,bool) for k,v in item.items() if k not in ('shape','field','date','parts')))
            if 'parts' in item:
                check('shape' not in item)
                parts(item['parts'])
            else:
                check(item.get('shape') in ('bar','rect','cal'))
            if 'date' in item:
                check(item.get('shape')=='cal')
                item['date']='2000-01-01'
            if 'field' in item:
                check(item.get('shape')=='bar' and isinstance(item['field'],str)
                      and re.fullmatch('[a-z0-9_.-]{1,64}',item['field']))
                item['pct']=0
    text=encode(cfg)
    check(len(text.encode())<=12288)
    return text


def register_shared(app, service, require, request_body, audit):
    @app.post('/v1/gateway/shared-layouts')
    @require('gateway')
    def exchange():
        if service.gateways[g.gateway].get('share_layouts') is not True:
            raise APIError(403,'template sharing disabled')
        body=request_body()
        op=body.get('op')
        width=body.get('width')
        check(type(width) is int and width in HEIGHT)
        if op=='list':
            before=body.get('before',2**63-1)
            check(set(body)<={'op','width','before'} and type(before) is int and 0<before<2**63)
            with service.storage.transaction() as db:
                rows=db.execute('SELECT seq,id,revision,author,sha FROM shared_layout WHERE width=? AND seq<? ORDER BY seq DESC LIMIT 21',
                                (width,before)).fetchall()
            return dict(ok=True,items=[dict(id=k,revision=r,author=a,sha256=h) for _,k,r,a,h in rows[:20]],
                        before=rows[19][0] if len(rows)>20 else None)
        key=body.get('id')
        check(isinstance(key,str) and re.fullmatch('[a-z0-9][a-z0-9_-]{0,63}',key))
        if op=='get':
            rev=body.get('revision')
            check(set(body)=={'op','id','width','revision'} and type(rev) is int and 0<rev<2**63)
            with service.storage.transaction() as db:
                row=db.execute('SELECT body,sha FROM shared_layout WHERE id=? AND revision=? AND width=?',
                               (key,rev,width)).fetchone()
            if not row:
                raise APIError(404,'unknown layout version')
            if hashlib.sha256(row[0].encode()).hexdigest()!=row[1]:
                raise APIError(409,'layout checksum mismatch')
            return dict(ok=True,id=key,revision=rev,source=row[0],sha256=row[1])
        base=body.get('base')
        check(op=='publish' and set(body)=={'op','id','width','base','config'} and type(base) is int and 0<=base<2**63)
        text=layout_text(body['config'],width)
        sha=hashlib.sha256(text.encode()).hexdigest()
        with service.storage.transaction(write=True) as db:
            row=db.execute('SELECT revision,width,sha,author FROM shared_layout WHERE id=? ORDER BY revision DESC LIMIT 1',
                           (key,)).fetchone()
            latest=row[0] if row else 0
            if row and row[2]==sha and (base==latest or (base==latest-1 and row[3]==g.gateway)):
                return dict(ok=True,id=key,revision=latest,sha256=sha)
            if base!=latest or (row and row[1]!=width):
                return dict(ok=False,error='layout conflict',latest=latest),409
            db.execute('INSERT INTO shared_layout(id,revision,width,author,body,sha) VALUES (?,?,?,?,?,?)',
                       (key,latest+1,width,g.gateway,text,sha))
        audit('layout_publish',gateway=g.gateway,revision=latest+1)
        return dict(ok=True,id=key,revision=latest+1,sha256=sha)
