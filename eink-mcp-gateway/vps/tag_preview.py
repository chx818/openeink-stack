"""Render tag-local time estimates using the two firmware font tables, never a host font."""
from datetime import datetime, timedelta
import calendar
import json
from pathlib import Path
from PIL import Image, ImageDraw

GLYPHS = json.loads(Path(__file__).with_name('tag_glyphs.json').read_text(encoding='utf8'))
EPOCH = datetime(2000, 1, 1)
LIMIT = 36525 * 86400
CARD_SIZES = {212:1264,250:1728}


def widgets(w, raw):
    """Reject unsupported, overlapping or out-of-bounds native records."""
    hi = w == 250
    units, line = (10,18) if hi else (9,14)
    boxes = []
    for pos in range(len(raw)-144,len(raw),8):
        op,x,y,s,red,a,b,reserved = raw[pos:pos+8]
        if not op:
            if any(raw[pos:pos+8]):
                raise ValueError('unused widget')
            continue
        if op>11 or not 1<=s<=8 or reserved or red>1 or (red and op in (1,3,8,11)):
            raise ValueError('bad widget')
        if op==9:
            if s!=1 or a<2*units or b<(16 if hi else 13):
                raise ValueError('bad month grid')
            dx,dy=7*a,6*b+(16 if hi else 13)
        elif op==11:
            if s!=1 or not a or not b:
                raise ValueError('bad progress')
            dx,dy=a,b
        else:
            if op==10 and a+256*b>=36525:
                raise ValueError('bad countdown')
            dx=s*((16 if hi else 14) if op==7 else units*(5 if op in (1,8,10) else 4 if op==4 else 2))
            dy=s*line
        if x+dx>w or y+dy>(122 if hi else 104) or any(
                x<r and l<x+dx and y<bottom and top<y+dy for l,top,r,bottom in boxes):
            raise ValueError('widget bounds')
        boxes.append((x,y,x+dx,y+dy))
        yield op,x,y,s,red,a,b


def simulate(meta,raw,planes,stamp):
    sample=meta['sampled_at']
    wall=EPOCH+timedelta(seconds=min(LIMIT-1,meta['local_seconds']+max(0,int(stamp)-sample)))
    temp=meta['temperature_c']
    w=meta['width']
    hi=w==250
    unit=10 if hi else 9
    wide=16 if hi else 14
    bits=GLYPHS[str(w)]
    pens=[ImageDraw.Draw(layer) for layer in planes]

    def rect(x,y,dx,dy,red=0):
        if dx and dy:
            pens[red].rectangle((x,y,x+dx-1,y+dy-1),fill=0)

    def label(x,y,i,s=1,red=0,rows=None):
        for j,row in enumerate(bits[i][:rows]):
            for k in range(unit if i<10 else wide):
                if row & (1<<(wide-1-k)):
                    rect(x+k*s,y+j*s,s,s,red)

    def number(x,y,n,digits,s=1,red=0):
        for i,c in enumerate(str(n).zfill(digits)[-digits:]):
            label(x+i*unit*s,y,int(c),s,red,16 if hi else 13)

    def grid(x,y,step,pitch):
        first,days=calendar.monthrange(wall.year,wall.month)
        for col in range(7):
            label(x+col*step+(step-wide)//2,y,12 if col==6 else 15+col,1,int(col>=5),16 if hi else 13)
        for day in range(1,days+1):
            row,col=divmod(first+day-1,7)
            top=y+(row+1)*pitch
            left=x+col*step
            count=1+(day>=10)
            today=int(day==wall.day)
            number(left+(step-count*unit)//2,top,day,count,1,today)
            if today:
                rect(left+1,top+(15 if hi else 12),step-2,1,1)

    weekday=12 if wall.weekday()==6 else 15+wall.weekday()
    if meta['kind']=='classic':
        # The sender only permits the two standard five-row styles.
        x,y,dx,dy,bar,offsets,colon=(9,22,28,47,5,(0,33,78,111),(67,11,20,5)) if hi else (
            7,19,24,40,4,(0,28,67,95),(58,10,16,4))
        mid=(dy-bar)//2
        for n,off in enumerate(offsets):
            mask=(63,6,91,79,102,109,125,7,127,111)[int(wall.strftime('%H%M')[n])]
            for top,flag in ((0,1),(mid,64),(dy-bar,8)):
                if mask&flag:
                    rect(x+off+bar,y+top,dx-2*bar,bar,int(n<2))
            for left,upper,lower in ((0,32,16),(dx-bar,2,4)):
                if mask&upper:
                    rect(x+off+left,y+bar,bar,mid-bar,int(n<2))
                if mask&lower:
                    rect(x+off+left,y+mid+bar,bar,dy-mid-2*bar,int(n<2))
        cx,cy,gap,size=colon
        for i in (0,gap):
            rect(x+cx,y+cy+i,size,size)
        rect(*( (9,73,232,2) if hi else (6,62,200,2) ),1)
        left=8 if hi else 6
        for i in [*map(int,str(wall.year)),10,*map(int,str(wall.month)),11,*map(int,str(wall.day)),12,13,14,weekday]:
            if i==13:
                left+=6 if hi else 4
            label(left,2,i,rows=18 if hi else 14)
            left+=unit if i<10 else wide
        if temp is not None:
            seq=[21] if temp<0 else []
            seq.extend(map(int,str(abs(temp))))
            seq.extend((22,23))
            for j,i in enumerate(reversed(seq)):
                # The firmware clips the degree and C glyphs to numeric cells.
                for v,row in enumerate(bits[i]):
                    for k in range(unit):
                        if row & (1<<(wide-1-k)):
                            rect((244 if hi else 211)-(j+1)*unit+k,(2 if hi else 1)+v,1,1)
        for off,sw,sh,sx,sy in ([(0,80,51,164,20),(510,232,42,9,77)] if hi else
                                [(0,64,45,144,16),(360,200,36,6,67)]):
            planes[0].paste(0,(sx,sy,sx+sw,sy+sh),Image.frombytes('1',(sw,sh),raw[off:off+sw*sh//8]))
    else:
        for op,x,y,s,red,a,b in widgets(w,raw):
            step=unit*s
            if op==1:
                number(x,y,wall.hour,2,s)
                number(x+3*step,y,wall.minute,2,s)
                for j in (4,10 if hi else 8):
                    rect(x+2*step+3*s,y+j*s,2*s,2*s)
            elif op<=6:
                number(x,y,(0,0,wall.hour,wall.minute,wall.year,wall.month,wall.day)[op],4 if op==4 else 2,s,red)
            elif op==7:
                label(x,y,weekday,s,red,16 if hi else 13)
            elif op==8 and temp is not None:
                if temp<0:
                    label(x,y,21,s)
                number(x+step,y,abs(temp),2,s)
                label(x+3*step,y,22,s)
                label(x+4*step,y,23,s)
            elif op==9:
                grid(x,y,a,b)
            elif op==10:
                number(x,y,max(0,a+256*b-(wall-EPOCH).days),5,s,red)
            elif op==11:
                rect(x,y,(wall.hour*60+wall.minute)*a//1440,b)
    return wall.isoformat(timespec='minutes')
