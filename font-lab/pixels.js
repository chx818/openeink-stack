// M3 bitmap tables. Each record is U+xxxx, advance, then big-endian rows.
const glyphs=new Map();
for(const [size,encoded] of [[16,'@LARGE@'],[12,'@SMALL@']]){
  if(!encoded)continue;
  const data=new DataView(Uint8Array.from(atob(encoded),c=>c.charCodeAt(0)).buffer);
  const index=new Map();
  for(let p=0;p<data.byteLength;p+=3+2*size) index.set(data.getUint16(p),p+2);
  glyphs.set(size,{data,index});
}
const dots=()=>$('#mode').value==='dots';
$('#mode').onchange=()=>{$('#yahei').hidden=dots();preview()};
function drawLine(text,x,y,width,height){
  const size=height<16?12:16;
  const {data,index}=glyphs.get(size);
  const top=y+Math.floor((height-size)/2);
  let left=0;
  for(const ch of text.normalize('NFC')){
    const p=index.get(ch.codePointAt(0));
    if(p===undefined)return '缺少「'+ch+'」，请换字或切换微软雅黑';
    const advance=data.getUint8(p);
    if(left+advance>width)return '超宽，最多可放 '+Math.floor(width/size)+' 个全角字';
    for(let row=0;row<size;row++){
      const bits=data.getUint16(p+1+row*2);
      for(let k=0;k<advance;k++)if(bits&(0x8000>>k))ctx.fillRect(x+left+k,top+row,1,1);
    }
    left+=advance;
  }
  return '';
}
