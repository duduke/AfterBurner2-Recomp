// Version 1 authoring constraints mirror custom_stage_json.hpp. The game
// performs final ROM, asset and advanced section checks when loading a file.
'use strict';
const Stage = (() => {
  const tracks = {events:'Events',enemy_waves:'Waves',scenery_patterns:'Scenery'};
  const events = ['music_transition','clear_horizon_flags',null,'clear_horizon_flags_alt',
    'set_horizon_flag','nop_5','nop_6','set_horizon_target','set_ground_flag','clear_ground_flag',
    'set_scroll_state','set_cloud_control','stage_advance','set_camera_bounds','refuel',
    'set_stage_mode','special_road_exit','special_road_enter',null,'set_bank_drift_flag','set_horizon_scroll'];
  const waves = ['standard','parameterized','dual_param'];
  const options = {
    objective:['combat','takeoff','landing','refuel'],
    environment:['sea','carrier','runway','canyon','jungle','night'],
    music:['inherit','maximum_power','final_take_off','red_out','super_stripe','after_burner','city_202'],
    entry:['level','dive','climb','roll'],
    mutators:['night','fog','storm','turbulence','flak_alley','ace_pilots','swarm','afterburner'],
    patterns:['v','line','echelon','diamond'],entries:['front','rear','left','right','dive'],
    flip:['none','columns','rows','both']
  };
  const colors={sky:[47,82,134],haze:[255,155,87],water:[26,72,91]};
  function create(kind='combat'){
    const [name,environment,slot]={
      combat:['Copper Strait','sea',1], landing:['Deck Approach','carrier',13],
      takeoff:['Runway Launch','runway',5],refuel:['Rendezvous','sea',3]
    }[kind];
    const data={version:1,name,objective:kind,environment,slot,source_stage:slot};
    if(kind==='combat')Object.assign(data,{
      music:'after_burner',presentation:{ocean:structuredClone(colors),clouds:true},
      events:[{tick:16,command:'set_cloud_control',params:[1]},{tick:96,command:'clear_horizon_flags'}],
      enemy_waves:[{tick:40,command:'standard',formation:1},{tick:128,command:'parameterized',formation:2}]
    });
    if(kind==='takeoff')Object.assign(data,{length:2200,width:45,start_distance:0,start_height:0,speed:0,glideslope:.06});
    if(kind==='landing')Object.assign(data,{length:300,width:70,start_distance:1200,start_height:76,speed:80,glideslope:.06,seamless_takeoff:true});
    if(kind==='refuel')Object.assign(data,{length:2200,width:45,start_distance:220,start_height:-5,speed:140,glideslope:.06,tanker_span:50});
    return data;
  }
  function item(track,tick){
    if(track==='events')return {tick,command:'set_cloud_control',params:[1]};
    if(track==='enemy_waves')return {tick,command:'standard',formation:1};
    return {tick,rows:Array(16).fill('................'),objects:{1:'0x3b',2:'0x3c'}};
  }
  function command(track,value){
    if(track==='events')return typeof value==='number'?events[value]:value==='landing'?'set_stage_mode':value;
    if(value===undefined || value==='enemy_wave')return waves[0];
    if(/^formation_[012]$/.test(value))return waves[value.at(-1)];
    return typeof value==='number'?waves[value]:value;
  }
  function validate(s){
    function check(ok,why){if(!ok)throw Error(why)}
    const object=x=>x && typeof x==='object' && !Array.isArray(x);
    const num=(x,min,max,field,integer=true)=>check((integer?Number.isInteger(x):Number.isFinite(x))&&x>=min&&x<=max,
      field+' needs '+(integer?'an integer':'a number')+' from '+min+' to '+max);
    const choice=(name,v)=>check(options[name].includes(v),'Unknown '+name+' value');
    check(object(s) && s.version===1,'Open a version 1 stage JSON file');
    const fields = new Set(('$schema version name objective environment slot source_stage enemy_stage scenery_stage '+
      'music road_setup sky_setup curve_setup replace_events events replace_enemy_waves enemy_waves '+
      'length width start_distance start_height speed glideslope tanker_span seamless_takeoff player_landing '+
      'carrier_landing carrier_art presentation layers asset_packs music_file sprites rom_patches '+
      'scenery_patterns palette_patches boss mission conditions formations entry mutators').split(' '));
    for(const k of Object.keys(s))check(fields.has(k),'Unknown stage property '+k);
    check(typeof s.name==='string' && s.name.trim(),'Enter a stage name');
    for(const k of ['environment','objective','entry','music'])if(k in s){
      if(k==='music' && typeof s.music==='number')num(s.music,0,255,k);
      else choice(k,s[k]);
    }
    check(s.environment!=='sea'||['combat','refuel'].includes(s.objective),'Sea requires combat or refuel');
    for(const [k,min,max] of [['length',250,10000],['width',20,200],['start_distance',0,10000],
      ['start_height',-50,2000],['speed',0,250],['glideslope',.01,.2],['tanker_span',20,100]])
      if(k in s)num(s[k],min,max,k,false);
    if('slot' in s)num(s.slot,1,22,'Slot');
    for(const k of ['source_stage','enemy_stage','scenery_stage'])if(k in s)num(s[k],1,23,k);
    for(const k of ['conditions','formations','presentation'])if(k in s)check(object(s[k]),'Invalid '+k);
    for(const k of ['replace_events','replace_enemy_waves','player_landing','seamless_takeoff','carrier_landing'])
      if(k in s)check(typeof s[k]==='boolean','Invalid '+k);
    if(s.presentation && 'ocean' in s.presentation){
      check(object(s.presentation.ocean),'Invalid ocean');
      for(const color of Object.values(s.presentation.ocean)){
        check(Array.isArray(color)&&color.length===3,'Use RGB triples');
        color.forEach(v=>num(v,0,255,'Color'));
      }
    }
    for(const k of ['night','fog','wind','rain','lightning','turbulence','flak','searchlights']){
      if(s.conditions && k in s.conditions)num(s.conditions[k],k==='wind'?-1:0,k==='searchlights'?6:1,k,k==='searchlights');
    }
    const f=s.formations||{};
    for(const [k,min,max] of [['seed',0,2147483647],['waves',1,60],['spacing',1.5,30],['start_tick',0,65000],['ships',0,4],['aggression',0,1]])
      if(k in f)num(f[k],min,max,k,!['spacing','aggression'].includes(k));
    if('size' in f){
      check(Array.isArray(f.size)&&f.size.length===2,'Use two squadron sizes');
      num(f.size[0],1,8,'Minimum size');num(f.size[1],f.size[0],8,'Maximum size');
    }
    for(const k of ['patterns','entries','mutators']){
      const parent=k==='mutators'?s:f;
      if(k in parent){
        check(Array.isArray(parent[k])&&(k==='mutators'||parent[k].length),'Choose at least one '+k+' option');
        parent[k].forEach(v=>choice(k,v));
      }
    }
    for(const track of Object.keys(tracks)){
      if(!(track in s))continue;
      check(Array.isArray(s[track]),track+' must be an array');
      for(const row of s[track]){
        check(object(row),'Invalid '+track+' row');
        num(row.tick,0,65534,'Tick');
        if(track==='scenery_patterns'){
          check(object(row.objects)&&Array.isArray(row.rows)&&row.rows.length>=1&&row.rows.length<=16,'Invalid scenery grid');
          if('flip' in row)choice('flip',row.flip);
          for(const [key,obj] of Object.entries(row.objects)){
            check(/^[1-9a-f]$/i.test(key),'Invalid object key');
            if(typeof obj==='string')check(/^0x[0-9a-f]{1,2}$/i.test(obj),'Use hex object IDs, e.g. 0x3b');
            else num(obj,0,255,'Object ID');
          }
          for(const cells of row.rows){
            check(typeof cells==='string'&&/^[.0-9a-f]{16}$/i.test(cells),'Each scenery row needs 16 cells');
            for(const c of cells)check('.0'.includes(c)||c.toUpperCase() in row.objects||c.toLowerCase() in row.objects,'Unmapped object '+c);
          }
          continue;
        }
        const cmd=command(track,row.command);
        check(cmd && (track==='events'?events:waves).includes(cmd),'Unsupported '+track+' command at tick '+row.tick);
        const formation=track==='enemy_waves'&&'formation' in row;
        if(formation)num(row.formation,0,255,'Formation');
        const bytes=row.params===undefined?[]:row.params;
        check(Array.isArray(bytes)&&bytes.length<=(formation?4:5),'Too many parameter bytes at tick '+row.tick);
        bytes.forEach(v=>num(v,0,255,'Parameter'));
        if(cmd==='music_transition')check([0,4,8,12].includes((bytes[1]||0)*256+(bytes[2]||0)),'Music transition needs bytes 2–3 to encode 0, 4, 8 or 12');
      }
    }
    return s;
  }
  return {options,tracks,events:events.filter(Boolean),waves,colors,create,item,command,validate};
})();
if(typeof module!=='undefined')module.exports=Stage;
