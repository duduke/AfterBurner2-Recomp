'use strict';
const $ = id => document.getElementById(id);
const pretty = s => String(s).replaceAll('_',' ').replace(/^./,c=>c.toUpperCase());
const tint = {events:'var(--blue)',enemy_waves:'var(--orange)',scenery_patterns:'var(--green)'};
let data=Stage.create(), track='enemy_waves', index=0, tab='Route', brush='1';
let saved='', starter=true, filename='copper-strait.json', undo=[], redo=[];
const selected=()=>data[track]?.[index];
const snapshot=()=>({data:structuredClone(data),track,index});
const dirty=()=>saved!==JSON.stringify(data);
function message(text,bad=false){
  $('status').textContent=text;
  $('status').className=bad?'bad':'';
}
function change(fn){
  const before=snapshot();
  try{
    fn();
    Stage.validate(data);
    undo.push(before);
    if(undo.length>60)undo.shift();
    redo=[];
    render();
  }catch(error){
    ({data,track,index}=before);
    render();
    message(error.message,true);
  }
}
function restore(from,to){
  if(!from.length)return;
  to.push(snapshot());
  ({data,track,index}=from.pop());
  render();
}
function node(parent,tag,text,cls){
  const el=document.createElement(tag);
  if(text!==undefined)el.textContent=text;
  if(cls)el.className=cls;
  parent.append(el);
  return el;
}
const line=p=>node(p,'div','','flex');
function button(p,name,fn,cls){
  const b=node(p,'button',name,cls);
  b.onclick=fn;
  return b;
}
const hint=(p,text)=>node(p,'p',text);
const heading=(p,title)=>node(p,'h3',title);
function field(p,title,value,update,type='text'){
  const label=node(p,'label',title);
  const choices=Array.isArray(type);
  const el=node(label,choices?'select':'input');
  if(choices){
    const all=type.includes(value)?type:[value,...type];
    all.forEach(x=>el.add(new Option(x===''?'Automatic':pretty(x),String(x))));
  }else el.type=type;
  el.value=value;
  el.onchange=()=>change(()=>update(el.value));
  return el;
}
function number(p,title,obj,key,fallback='',optional=false){
  field(p,title,obj[key]??fallback,v=>{
    if(v===''&&optional)delete obj[key];
    else if(!v)throw Error('Enter '+title);
    else obj[key]=Number(v);
  },'number').step='any';
}
function pick(p,title,obj,key,fallback){
  field(p,title,obj[key]??fallback,v=>obj[key]=v,Stage.options[key]);
}
function check(p,title,on,update){
  const label=node(p,'label','','check');
  const el=node(label,'input');
  el.type='checkbox';el.checked=!!on;
  el.onchange=()=>change(()=>update(el.checked));
  node(label,'span',title);
}
function flags(p,obj,key,defaults=[]){
  const values=obj[key]??defaults;
  Stage.options[key].forEach(name=>check(p,pretty(name),values.includes(name),on=>{
    obj[key]=on?[...values,name]:values.filter(x=>x!==name);
  }));
}
function controls(){
  const p=$('settings');
  p.replaceChildren();$('tabs').replaceChildren();
  for(const name of ['Route','Sky','Enemies'])button($('tabs'),name,()=>{tab=name;controls()},tab===name?'active':'');
  if(tab==='Route'){
    field(p,'Stage name',data.name,v=>data.name=v.trim());
    pick(p,'Environment',data,'environment','carrier');
    pick(p,'Objective',data,'objective','landing');
    const pair=line(p);
    number(pair,'Stage slot',data,'slot','',true);
    number(pair,'Source stage',data,'source_stage','',true);
    const donors=line(p);
    number(donors,'Enemy stage',data,'enemy_stage','',true);
    number(donors,'Scenery stage',data,'scenery_stage','',true);
    hint(p,'Slots 1–22 · donors 1–23. Leave blank for automatic selection.');
    pick(p,'Music',data,'music','inherit');
    pick(p,'Entry maneuver',data,'entry','level');
    heading(p,'Donor streams');
    check(p,'Replace events',data.replace_events,v=>data.replace_events=v);
    check(p,'Replace waves & scenery',data.replace_enemy_waves,v=>data.replace_enemy_waves=v);
    hint(p,'Unchecked lanes merge your cues with the source stage.');
    if(data.objective!=='combat'){
      heading(p,'Approach');
      for(const key of ['length','width','start_distance','start_height','speed','glideslope','tanker_span'])
        number(p,pretty(key),data,key,'',true);
      for(const key of ['seamless_takeoff','player_landing','carrier_landing'])
        check(p,pretty(key),data[key],v=>data[key]=v);
    }
  }else if(tab==='Sky'){
    const palette=line(p);
    for(const k of ['sky','haze','water']){
      const rgb=data.presentation?.ocean?.[k]??Stage.colors[k];
      field(palette,pretty(k),'#'+rgb.map(x=>x.toString(16).padStart(2,'0')).join(''),v=>{
        ((data.presentation??={}).ocean??={})[k]=v.slice(1).match(/../g).map(x=>parseInt(x,16));
      },'color');
    }
    hint(p,'The study illustrates colors only. The game renders terrain and lighting.');
    heading(p,'Conditions');
    for(const k of ['night','rain','fog','lightning','turbulence','wind','flak','searchlights']){
      const row=line(p),value=data.conditions?.[k]??0;
      const el=field(row,pretty(k)+'   ·   '+value,value,v=>(data.conditions??={})[k]=Number(v),'range');
      el.min=k==='wind'?-1:0;el.max=k==='searchlights'?6:1;el.step=k==='searchlights'?1:.05;el.value=value;
      el.oninput=()=>{el.parentElement.firstChild.nodeValue=pretty(k)+'   ·   '+el.value};
    }
    heading(p,'Mutators');flags(p,data,'mutators');
  }else{
    const f=data.formations;
    check(p,'Generate squadrons',f,v=>{
      if(v)data.formations={seed:1,waves:8,start_tick:1600,spacing:5,aggression:.5};
      else delete data.formations;
    });
    hint(p,'Generated squadrons are separate from the individual enemy wave cues.');
    if(!f)return;
    number(p,'Seed',f,'seed',1);
    number(p,'Start tick',f,'start_tick',1600);
    const pair=line(p);
    number(pair,'Waves',f,'waves',8);
    number(pair,'Spacing (s)',f,'spacing',5);
    const size=line(p);
    for(const i of [0,1])field(size,i?'Max aircraft':'Min aircraft',(f.size??[3,5])[i],v=>(f.size??=[3,5])[i]=Number(v),'number');
    number(p,'Aggression (0–1)',f,'aggression',0);
    number(p,'Ships per wave',f,'ships',0);
    for(const key of ['patterns','entries']){heading(p,pretty(key));flags(p,f,key,Stage.options[key])}
  }
}
function select(key,i){track=key;index=i;render()}
function add(key,tick){
  change(()=>{
    track=key;
    const rows=data[key]??=[];
    rows.push(Stage.item(key,tick));index=rows.length-1;
  });
}
function timeline(){
  const rows=Object.keys(Stage.tracks).flatMap(key=>(data[key]||[]).map((row,i)=>({key,i,row})));
  rows.sort((a,b)=>a.row.tick-b.row.tick);
  const max=Math.min(65534,Math.max(160,Math.ceil(((rows.at(-1)?.row.tick||0)+8)/32)*32));
  $('timeline').replaceChildren();$('list').replaceChildren();
  $('scale').textContent='0 — '+max+' ticks';
  $('counter').textContent=rows.length+' cues';
  for(const [key,name] of Object.entries(Stage.tracks)){
    const lane=node($('timeline'),'div','','lane');
    lane.style.setProperty('--tint',tint[key]);
    button(lane,'+ '+name,()=>add(key,Math.min(65534,(rows.at(-1)?.row.tick||0)+16)));
    const rail=node(lane,'div','','rail');
    const tick=e=>Math.round(Math.max(0,Math.min(1,(e.clientX-rail.getBoundingClientRect().left)/rail.clientWidth))*max);
    rail.onclick=e=>{if(e.target===rail)add(key,tick(e))};
    (data[key]||[]).forEach((row,i)=>{
      const b=button(rail,'',()=>select(key,i),'dot'+(key===track&&i===index?' active':''));
      b.title=name+' · '+row.tick;b.setAttribute('aria-label',b.title);
      const move=t=>b.style.left=t/max*100+'%';
      move(row.tick);
      b.onpointerdown=e=>{
        b.setPointerCapture(e.pointerId);
        b.onpointermove=ev=>{move(tick(ev));$('scale').textContent='Tick '+tick(ev)};
        b.onpointercancel=render;
        b.onpointerup=ev=>{
          if(Math.abs(ev.clientX-e.clientX)>2)change(()=>{track=key;index=i;row.tick=tick(ev)});
          else select(key,i);
        };
      };
    });
  }
  if(!rows.length)hint($('list'),'Add an event, enemy wave or scenery pattern above.');
  for(const {row,key,i} of rows){
    const cue=button($('list'),'',()=>select(key,i),'cue'+(key===track&&index===i?' active':''));
    cue.style.setProperty('--tint',tint[key]);
    node(cue,'code',row.tick);
    node(cue,'b',Stage.tracks[key]);
    node(cue,'span',key==='scenery_patterns'?'Object grid':pretty(Stage.command(key,row.command)));
  }
}
function scenery(p,row){
  pick(p,'Flip',row,'flip','none');
  const keys=Object.keys(row.objects);
  if(!keys.includes(brush))brush=keys[0]||'.';
  const tool=field(p,'Brush · dot erases',brush,()=>{},['.',...keys]);
  tool.onchange=()=>{brush=tool.value;inspector()};
  if(brush!=='.')field(p,'ROM object ID (0–255)',Number(row.objects[brush]),v=>{
    if(!v)throw Error('Enter an object ID');
    row.objects[brush]=Number(v);
  },'number');
  hint(p,'Object IDs 59 and 60 are the left and right canyon walls.');
  if(keys.length<15)button(p,'+ Map object',()=>change(()=>{
    brush=[...'123456789ABCDEF'].find(k=>!keys.includes(k)&&!keys.includes(k.toLowerCase()));
    row.objects[brush]=59;
  }));
  const grid=node(p,'div','','grid');
  const cells=Array.from({length:16},(_,i)=>[...(row.rows[i]??row.rows.at(-1))]);
  const paint=(target,c)=>{
    target.textContent=c==='.'?'':c;target.className='.0'.includes(c)?'':'painted';
  };
  cells.forEach((r,y)=>r.forEach((c,x)=>{
    const b=node(grid,'button');
    paint(b,c);b.title='Column '+(x+1)+' · row '+(y+1);
    b.dataset.cell=y*16+x;
    b.onclick=e=>{if(!e.detail)change(()=>{r[x]=brush;row.rows=cells.map(a=>a.join(''))})};
  }));
  grid.onpointerdown=e=>{
    if(!e.target.dataset.cell)return;
    grid.setPointerCapture(e.pointerId);
    const stroke=ev=>{
      const el=document.elementFromPoint(ev.clientX,ev.clientY);
      if(!el?.dataset.cell || !grid.contains(el))return;
      const i=Number(el.dataset.cell);
      const ink=ev.shiftKey?'.':brush;
      cells[i>>4][i%16]=ink;paint(el,ink);
    };
    stroke(e);grid.onpointermove=stroke;grid.onpointercancel=inspector;
    grid.onpointerup=()=>change(()=>{row.rows=cells.map(r=>r.join(''))});
  };
  hint(p,'Drag to paint. Hold Shift to erase. The last row repeats until the next pattern.');
}
function inspector(){
  const p=$('inspector'),row=selected();
  p.replaceChildren();$('type').textContent='';
  if(!row){hint(p,'Select a cue to edit its timing and parameters.');return}
  $('type').textContent=Stage.tracks[track];$('type').style.color=tint[track];
  number(p,'Stage tick',row,'tick');
  if(track==='scenery_patterns')scenery(p,row);
  else{
    const wave=track==='enemy_waves';
    field(p,'Command',Stage.command(track,row.command),v=>row.command=v,wave?Stage.waves:Stage.events);
    if(wave)number(p,'Formation byte (optional)',row,'formation','',true);
    const limit=wave && 'formation' in row?4:5;
    field(p,'Parameters · up to '+limit+' bytes',(row.params??[]).join(', '),v=>{
      row.params=v.trim()?v.trim().split(/[,\s]+/).map(Number):[];
    });
    hint(p,'Use comma-separated values from 0 to 255. Omitted bytes are zero.');
  }
  heading(p,'Actions');
  const actions=line(p);
  button(actions,'Duplicate',()=>change(()=>{
    data[track].push({...structuredClone(row),tick:Math.min(row.tick+8,65534)});
    index=data[track].length-1;
  }));
  button(actions,'Delete',()=>change(()=>{data[track].splice(index,1);index=Math.min(index,data[track].length-1)}),'danger');
}

// A static palette study, deliberately independent of ROM data and game timing.
function landscape(){
  const ctx=$('art').getContext('2d');
  const palette={...Stage.colors,...data.presentation?.ocean};
  const color=k=>'rgb('+palette[k].join(',')+')';
  let seed=187;
  const random=()=>((seed=seed*16807%2147483647)/2147483647);
  function gradient(y,h,a,b){
    const g=ctx.createLinearGradient(0,y,0,y+h);
    g.addColorStop(0,a);g.addColorStop(1,b);ctx.fillStyle=g;ctx.fillRect(0,y,1120,h);
  }
  gradient(0,270,color('sky'),color('haze'));
  ctx.fillStyle='#fff4c9';ctx.beginPath();ctx.arc(793,209,66,0,2*Math.PI);ctx.fill();
  for(let i=0;i<54;i++){
    ctx.fillStyle=i%2?'#fff1cb44':'#ffce9b44';
    ctx.fillRect(random()*1120,136+random()*113,20+random()*145,1+random()*4);
  }
  for(let j=0;j<4;j++){
    ctx.beginPath();ctx.moveTo(0,272);
    for(let x=0;x<=1120;x+=8){
      const height=(.3+Math.abs(x-695)/620)*(80-14*j);
      ctx.lineTo(x,265-height*(.9+.35*Math.sin(x/51+j*4)+.16*Math.cos(x/16+j)+random()*.14));
    }
    ctx.lineTo(1120,272);ctx.fillStyle=['#58466655','#44385688','#24354daa','#172a3cdd'][j];ctx.fill();
  }
  gradient(270,178,color('haze'),color('water'));
  ctx.fillStyle=color('water');ctx.globalAlpha=.6;ctx.fillRect(0,270,1120,178);ctx.globalAlpha=1;
  for(let i=0;i<920;i++){
    const x=random()*1120,y=random()*178;
    ctx.fillStyle=Math.abs(x-780)<(y*.4+32)*random()?'#ffecacca':i%2?'#0a22301f':'#bceaff20';
    ctx.fillRect(x,270+y,random()*(12+y/4),1+y/110);
  }
  for(const [x,y,w] of [[0,321,354],[1120,305,-204],[0,372,220],[1120,430,-340]]){
    ctx.beginPath();ctx.moveTo(x,y);ctx.lineTo(x,y-75);
    for(let i=0;i<=25;i++)ctx.lineTo(x+w*i/25,y-(1-i/25)*(50+random()*18+17*Math.sin(i/2)));
    ctx.closePath();ctx.fillStyle=y>350?'#122132':'#23364a';ctx.fill();
  }
  ctx.fillStyle='rgba(8,16,37,'+(data.conditions?.night||0)*.7+')';ctx.fillRect(0,0,1120,448);
  ctx.fillStyle='rgba(207,222,233,'+(data.conditions?.fog||0)*.55+')';ctx.fillRect(0,0,1120,448);
  gradient(0,152,'#0b152c99','#0b152c00');
}
function render(){
  $('undo').disabled=!undo.length;$('redo').disabled=!redo.length;
  $('slot').textContent='Slot '+(data.slot??'Auto')+'   /   '+(data.objective??'landing')+'   /   '+(data.environment??'carrier');
  $('name').textContent=data.name;
  controls();landscape();timeline();inspector();
  message((dirty()?'Unsaved changes':starter?'Starter stage':'Saved')+'  ·  '+filename);
}
function dialog(title){
  const p=$('body');p.replaceChildren();$('title').textContent=title;
  $('dialog').showModal();
  return p;
}
function load(value,file,isNew){
  Stage.validate(value);
  if(dirty() && !confirm('Discard the current unsaved changes?'))return;
  starter=false;data=value;filename=file;track=Object.keys(Stage.tracks).find(k=>data[k]?.length)||'events';
  index=0;tab='Route';undo=[];redo=[];
  saved=isNew?'':JSON.stringify(data);
  render();
}
$('new').onclick=()=>{
  const p=dialog('New stage');
  hint(p,'Choose a starting point. Each template uses the existing arcade stage setup.');
  for(const kind of Stage.options.objective)button(p,pretty(kind),()=>{
    $('dialog').close();
    load(Stage.create(kind),kind+'.json',true);
  });
};
$('open').onclick=()=>$('file').click();
$('file').onchange=async e=>{
  const file=e.target.files[0];e.target.value='';
  if(!file)return;
  try{
    if(file.size>4194304)throw Error('Open the stage JSON file, up to 4 MB');
    load(JSON.parse(await file.text()),file.name,false);
  }catch(err){message(err.message,true)}
};
$('source').onclick=()=>{
  const p=dialog('Stage JSON');
  hint(p,'Edit advanced settings here. Applying changes creates one undo step.');
  const area=node(p,'textarea');area.spellcheck=false;area.value=JSON.stringify(data,null,2);
  const error=node(p,'p','','bad');
  button(p,'Apply JSON',()=>{
    try{
      const next=Stage.validate(JSON.parse(area.value));
      change(()=>{data=next;index=0});
      $('dialog').close();
    }catch(err){error.textContent=err.message}
  },'primary');
};
$('save').onclick=async()=>{
  try{
    const file=new Blob([JSON.stringify(Stage.validate(data),null,2)+'\n'],{type:'application/json'});
    const state=JSON.stringify(data);
    if(window.showSaveFilePicker){
      const handle=await showSaveFilePicker({suggestedName:filename,types:[{description:'Stage JSON',accept:{'application/json':['.json']}}]});
      const writer=await handle.createWritable();
      await writer.write(file);await writer.close();
      starter=false;filename=handle.name;saved=state;
      message((dirty()?'Unsaved changes':starter?'Starter stage':'Saved')+'  ·  '+filename);
    }else{
      const a=document.createElement('a');
      a.href=URL.createObjectURL(file);a.download=filename;a.click();
      setTimeout(()=>URL.revokeObjectURL(a.href),60000);
      message('Download requested · Check your downloads before closing.');
    }
  }catch(err){if(err.name!=='AbortError')message(err.message,true)}
};
$('help').onclick=()=>{
  const p=dialog('Playtest your stage');
  hint(p,'1. Save as a JSON file. For asset packs, keep stage.json beside the original art and audio folders.');
  hint(p,'2. In the game choose Custom Stage → Open Stage File. Choose your file, then Start Custom Stage.');
  hint(p,'3. Save further edits over that file. Press F5 in the game to reload from disk.');
  hint(p,'The editor checks common authoring errors. The game validates advanced settings, ROM data and referenced assets.');
};
$('undo').onclick=()=>restore(undo,redo);
$('redo').onclick=()=>restore(redo,undo);
window.addEventListener('keydown',e=>{
  if($('dialog').open || !(e.metaKey||e.ctrlKey))return;
  const key=e.key.toLowerCase();
  if(key==='s'){e.preventDefault();document.activeElement.blur();$('save').click()}
  if(key==='z'&&!e.target.matches('input,textarea')){
    e.preventDefault();$(e.shiftKey?'redo':'undo').click();
  }
});
window.addEventListener('beforeunload',e=>{
  if(dirty()){e.preventDefault();e.returnValue=true}
});
saved=JSON.stringify(data);
render();
