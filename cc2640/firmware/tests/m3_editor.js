// Test both legacy replies captured on the desk and layout-aware M3C v1.
// Only Web Bluetooth is replaced. Never connect to hardware.
(async()=>{
 const result=document.createElement('samp');
 document.body.append(result);
 const check=(ok,message)=>{if(!ok)throw Error(message)};
 const b64=bytes=>btoa(String.fromCharCode(...bytes));
 const hex=s=>Uint8Array.from(s.match(/../g),v=>parseInt(v,16));
 const samples=[
   ['40000101f783b432020000008857d8004f4d3343','46020101f783b432020000008857d8004f4d3343'],
   ['40000101f683b432000000008857d800004d3343','4600010100000000001108034b00d800004d3343']
 ];
 const data=[];
 const time=850638900;
 localSeconds=()=>time;
 const date=new Date(Date.UTC(2000,0,1)+time*1000);
 const localDate=new Date(date.getTime()+date.getTimezoneOffset()*60000);
 let variant,packets,ops,invalid,memory,stage;
 function fakeDevice(){
   let notify,disconnect;
   const ch={properties:{write:false},async startNotifications(){},
     addEventListener(_,fn){notify=fn},
     async writeValueWithoutResponse(q){
       const op=q[0],type=variant%2;
       ops.push(op);
       if(op!==76)packets.push(q.length,...q);
       const r=hex(samples[type][+(op===70)]);
       r[0]=op;
       if(variant>=2 && op===64)r[3]|=(type+1)<<4;
       if(op===76){
         if(variant<2)r[1]=2;
         else r.set([164,11,17,0,0,0,0,0,0,17,0,0,1],4);
       }
       if(variant>=4){
         if(op===76)r[3]|=24;
         if(op===81){const i=q[1]+q[2]*256+1;r[4]=i&255;r[5]=i>>8}
         if(op===77){r.set(memory.slice(q[1]*8,q[1]*8+8),4);r[16]=q[1]}
         if(op===78)stage.set(q.slice(2),16*q[1]);
         if(op===79){
           check(le(crc(stage)).join()===q.slice(1).join(),'style CRC');
           memory=stage.slice();
         }
       }
       if(op===67)r[16]=q[1]+1;
       if(invalid==='unknown')r[3]=0x31;
       if(invalid==='status' && op===70)r[1]=8;
       if(invalid==='bad' && op===70)r[17]=0;
       ch.value=new DataView(r.buffer);
       notify({target:ch});
     }};
   const dev={name:'M3-CLK-ABCDEF',addEventListener(_,fn){disconnect=fn},
     gatt:{connected:false,async connect(){this.connected=true;return this},
       disconnect(){this.connected=false;disconnect({target:dev})},
       async getPrimaryService(id){check(id===service,'wrong service');return this},
       async getCharacteristic(id){check(id===uuid,'wrong characteristic');return ch}
     }};
   return dev;
 }
 Object.defineProperty(navigator,'bluetooth',{value:{async requestDevice(){return fakeDevice()}}});
 try{
   const values=fields.map(e=>e.value);
   for(variant=0;variant<4;variant++){
     const big=variant%2;
     const blocks=big?108:79;
     ops=[];packets=[];
     await $('#connect').onclick();
     check(active && active.blocks===blocks && !$('#send').disabled,'layout '+variant);
     check(ops.join()===(variant<2?'64,70,76':'64,76'),'non-query on connect');
     check(variant<2?temperature===null:temperature===17 && $('#volt').textContent.includes('2.98 V'),'sensor display');
     check(fields.every((e,i)=>e.value===values[i]),'draft lost');
     fields[0].value='晴'.repeat(6);check(!preview() && $('#send').disabled,'width');
     fields[0].value='晴'.repeat(5);check(preview(),'5 characters');
     fields[0].value='🐋';check(!preview(),'missing');
     fields.forEach(e=>e.value='');check(preview().every(v=>!v),'clear');
     fields[3].value='读'.repeat(big?14:12);check(preview(),'line limit');
     fields[3].value+='读';check(!preview(),'upper limit');
     fields.forEach((e,i)=>e.value=values[i]);
     temperature=17;
     const expected=preview(localDate);
     const png=canvas.toDataURL().split(',')[1];
     packets=[];ops=[];
     for(const id of ['sync','send','clean'])await $('#'+id).onclick();
     check(ops.join()===[65,64,76,66,...Array(blocks).fill(67),68,64,76,69,64,76].join(),'commands');
     data.push({png,packets:b64(packets),expected:b64(expected)});
     await $('#connect').onclick();
     check(!active && $('#send').disabled && $('#sync').disabled,'retained layout');
   }
   for(variant=4;variant<6;variant++){
     const i=variant%2;
     memory=Uint8Array.of(0,0,0,128,...base[i],0,0,0);stage=new Uint8Array(32);
     packets=[];ops=[];
     await $('#connect').onclick();
     check(supported&&saved&&$('#apply').disabled,'style detection');
     const oldTemplates=[{"format":"M3-face-1","flags":0,"small":{"clock":[7,19],"note":[144,16],"schedule":[6,67],"line":[6,62,200,2],"date":[6,2],"temperatureRight":[211,1],"digits":[0,28,67,95],"colon":[58,10,16,4],"segment":[24,40,4]},"large":{"clock":[9,22],"note":[164,20],"schedule":[9,77],"line":[9,73,232,2],"date":[8,2],"temperatureRight":[244,2],"digits":[0,33,78,111],"colon":[67,11,20,5],"segment":[28,47,5]}},{"format":"M3-face-1","flags":0,"small":{"clock":[87,19],"note":[4,16],"schedule":[6,67],"line":[6,62,200,2],"date":[6,2],"temperatureRight":[211,1],"digits":[0,28,67,95],"colon":[58,10,16,4],"segment":[24,40,4]},"large":{"clock":[102,22],"note":[6,20],"schedule":[9,77],"line":[9,73,232,2],"date":[8,2],"temperatureRight":[244,2],"digits":[0,33,78,111],"colon":[67,11,20,5],"segment":[28,47,5]}},{"format":"M3-face-1","flags":0,"small":{"clock":[7,19],"note":[144,16],"schedule":[6,67],"line":[6,62,200,1],"date":[6,2],"temperatureRight":[211,1],"digits":[0,28,67,95],"colon":[58,10,16,4],"segment":[24,40,2]},"large":{"clock":[9,22],"note":[164,20],"schedule":[9,77],"line":[9,73,232,1],"date":[8,2],"temperatureRight":[244,2],"digits":[0,33,78,111],"colon":[67,11,20,5],"segment":[28,47,3]}},{"format":"M3-face-1","flags":4,"small":{"clock":[7,19],"note":[144,16],"schedule":[6,67],"line":[6,62,200,2],"date":[6,2],"temperatureRight":[211,1],"digits":[0,28,67,95],"colon":[58,10,16,4],"segment":[24,40,4]},"large":{"clock":[9,22],"note":[164,20],"schedule":[9,77],"line":[9,73,232,2],"date":[8,2],"temperatureRight":[244,2],"digits":[0,33,78,111],"colon":[67,11,20,5],"segment":[28,47,5]}},{"format":"M3-face-1","flags":57,"small":{"clock":[87,19],"note":[4,16],"schedule":[6,67],"line":[6,62,200,2],"date":[6,2],"temperatureRight":[211,1],"digits":[0,28,67,95],"colon":[58,10,16,4],"segment":[24,40,2]},"large":{"clock":[102,22],"note":[6,20],"schedule":[9,77],"line":[9,73,232,2],"date":[8,2],"temperatureRight":[244,2],"digits":[0,33,78,111],"colon":[67,11,20,5],"segment":[28,47,3]}}];
     for(const [j,obj] of oldTemplates.entries()){
       options(0);$('#preset').selectedIndex=[0,1,2,4,5][j];$('#preset').onchange({target:$('#preset')});
       const expected=packed(i).join();
       importFace(obj);check(packed(i).join()===expected,'archived layout '+j);
       $('#view').value=3;preview();$('#view').value=0;preview();
       check(packed(i).join()===expected,'round trip '+j);
     }
     options(0);preset(1);
     const obj=template();
     obj.flags=57;
     obj.small.segment[2]=2;obj.large.segment[2]=3;
     importFace(JSON.parse(JSON.stringify(obj)));
     const bad=template();bad.small.note=[5,20];
     let caught=false;try{importFace(bad)}catch{caught=true}
     check(caught,'unsafe overlap');
     $('#mode').selectedIndex=1;$('#rate').value=-394;$('#offset').value=2;preview();
     check(!$('#apply').disabled,'unable to apply');
     await $('#apply').onclick();
     check(saved&&saved[0]===57&&saved[1]===2&&$('#apply').disabled,'readback '+statusLine.textContent);
     await $('#send').onclick();
     check(active&&ops.filter(x=>x===79).length===1,'commit');
     preview(localDate);
     data.push({png:canvas.toDataURL().split(',')[1],packets:b64(packets),obj});
     const scenes=[];
     for(const v of [1,3,2,2,2,2]){
       $('#view').value=v;
       if(v===2){
         if(scenes.length===2)$('#demo').click();else $('#blank').click();
         const img=document.createElement('canvas');img.width=canvas.width;img.height=canvas.height;
         const g=img.getContext('2d');g.fillStyle=red;g.fillRect(0,0,img.width,3);
         g.fillStyle='black';g.fillRect(20,55,125,2);g.fillRect(0,0,3,img.height);
         source=img;refreshArt();
         if(scenes.length>=4){
           $('#recipes').selectedIndex=scenes.length-4;$('#useRecipe').click();
         }
         if(scenes.length===3){
           $('#caption').value='每天进步一点点';placeText(16,24);
           $('#caption').value='星光不负赶路人';$('#fontColor').selectedIndex=1;placeText(58,72);
         }
       }
       preview(localDate);
       check(!$('#apply').disabled,'scene '+v+' '+$('#hint').textContent);
       const json=template();
       await $('#apply').onclick();
       check(active&&saved[29]===v,'canvas upload '+statusLine.textContent);
       preview(localDate);scenes.push({png:canvas.toDataURL().split(',')[1],packets:b64(packets),json});
     }
     data[data.length-1].scenes=scenes;
     await restore();$('#view').value=0;preview();
     check(flags()===57&&$('#rate').value==='-394'&&$('#offset').value==='2'&&shapes[i][24]===(i?3:2),'saved clock after scenes');
     await $('#connect').onclick();
   }
   variant=0;
   for(invalid of ['unknown','status','bad']){
     ops=[];packets=[];await $('#connect').onclick();
     check(!active && $('#send').disabled && ops.every(op=>[64,70].includes(op)),'unsafe fallback');
   }
   result.textContent=JSON.stringify(data);
 }catch(e){result.textContent='ERROR '+e.stack}
})();
