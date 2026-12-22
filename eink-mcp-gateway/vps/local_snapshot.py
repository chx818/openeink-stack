"""Confirmed static tag pixels. Local snapshots never advance the VPS frame/ACK stream."""
import json
import zlib

from PIL import Image
from tag_preview import CARD_SIZES, LIMIT, widgets

SIZES = {212: (104, 5664), 250: (122, 8144), 400: (300, 30000)}


def valid(meta, info, now):
    if not isinstance(meta,dict):
        return False
    keys={'width','generation','confirmed_at','crc32'}
    if 'kind' in meta:
        if (meta['kind'] not in ('widgets','classic') or meta.get('width') not in (212,250)
                or type(meta.get('local_seconds')) is not int or not 0 <= meta['local_seconds'] < LIMIT
                or type(meta.get('sampled_at')) is not int or not 1700000000 <= meta['sampled_at'] <= now+300
                or (meta.get('temperature_c') is not None and
                    (type(meta['temperature_c']) is not int or not -40 <= meta['temperature_c'] <= 85))):
            return False
        keys.update(('kind','local_seconds','sampled_at','temperature_c'))
    return (set(meta)==keys and all(type(meta[k]) is int for k in ('width','generation','confirmed_at','crc32')) and meta['width'] in SIZES
            and (meta['width'] == 400) == (info['width'] == 400)
            and 0 <= meta['generation'] <= 0xffffffff and 0 <= meta['crc32'] <= 0xffffffff
            and 1700000000 <= meta['confirmed_at'] <= now + 300)


def valid_raster(meta,raw):
    w=meta['width']
    if meta.get('kind')=='classic':
        return len(raw)==CARD_SIZES[w]
    if len(raw)!=SIZES[w][1]:
        return False
    if w==400:
        return True
    try:
        return bool(list(widgets(w,raw))) == (meta.get('kind')=='widgets')
    except ValueError:
        return False


def identity(meta):
    return meta['width'], meta['generation'], meta['crc32']


def reconcile(db, gateway, members):
    # Absent means sharing is off. Null means rechecking a previously shared screen.
    saved = {name:(w,gen,crc) for name,w,gen,crc in db.execute(
        'SELECT display,width,generation,crc FROM local_snapshot WHERE gateway=?',(gateway,))}
    for name in saved:
        if 'snapshot' not in members.get(name, {}):
            db.execute('DELETE FROM local_snapshot WHERE gateway=? AND display=?',(gateway,name))
    return [name for name,item in members.items() if item.get('snapshot') and
            identity(item['snapshot']) != saved.get(name)]


def accept(db, gateway, name, raw, now):
    from service import APIError
    row = db.execute('SELECT seen,body FROM gateway_health WHERE gateway=?',(gateway,)).fetchone()
    member = json.loads(row[1]).get('displays',{}).get(name,{}) if row else {}
    meta = member.get('snapshot')
    if not meta or member.get('renderer') != 'local' or now - row[0] > 90:
        raise APIError(409,'no active snapshot request')
    w = meta['width']
    if not valid_raster(meta,raw):
        raise APIError(400,'canvas type, dimensions or widget data invalid')
    if zlib.crc32(raw) != meta['crc32']:
        raise APIError(409,'canvas changed or checksum mismatch')
    db.execute('INSERT OR REPLACE INTO local_snapshot VALUES (?,?,?,?,?,?,?)',
               (gateway,name,*identity(meta),meta['confirmed_at'],raw))
    return dict(ok=True,crc32=meta['crc32'])


def load(db, gateway, name, member):
    meta = member.get('snapshot')
    if not meta or member.get('renderer') != 'local':
        return None
    row = db.execute('SELECT confirmed,pixels FROM local_snapshot WHERE gateway=? AND display=? '
                     'AND width=? AND generation=? AND crc=?',(gateway,name,*identity(meta))).fetchone()
    if row and valid_raster(meta,row[1]) and zlib.crc32(row[1]) == meta['crc32']:
        return dict(meta,confirmed_at=row[0]),row[1]
    return None


def layers(w, raw):
    h = SIZES[w][0]
    if len(raw)==CARD_SIZES.get(w):
        return tuple(Image.new('1',(w,h),1) for _ in range(2))
    if w == 400:
        return tuple(Image.frombytes('1',(w,h),raw[i:i+15000]) for i in (0,15000))
    # Small tags store x-major ink bits, followed by padding and the widget table.
    plane = w*((h+7)//8)
    return tuple(Image.frombytes('1',(h,w),raw[i:i+plane],'raw','1;I')
                 .transpose(Image.Transpose.TRANSPOSE) for i in (0,plane))
