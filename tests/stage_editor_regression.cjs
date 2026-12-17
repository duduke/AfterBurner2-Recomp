// Run from the repository root with Node 18+ and the native inspector.
const assert=require('node:assert/strict');
const fs=require('node:fs');
const {execFileSync}=require('node:child_process');
const Stage=require('../assets/custom_stages/editor/stage.js');
const root='assets/custom_stages';
const files=fs.readdirSync(root).filter(f=>f.endsWith('.json')&&!f.endsWith('.schema.json'))
  .map(f=>root+'/'+f);
for(const dir of fs.readdirSync(root+'/packs')){
  const path=root+'/packs/'+dir+'/stage.json';
  if(fs.existsSync(path))files.push(path);
}
for(const file of files){
  const s=JSON.parse(fs.readFileSync(file));
  const original=structuredClone(s);
  Stage.validate(s);
  assert.deepEqual(JSON.parse(JSON.stringify(s)),original,file);
}
const combat=Stage.create();
const pattern=Stage.item('scenery_patterns',72);
pattern.rows[0]='1..............2';
const custom={...combat,scenery_patterns:[pattern],conditions:{fog:.3,wind:-.4},
  formations:{waves:3,spacing:4,patterns:['line','v'],entries:['front'],size:[2,4],aggression:.6}};
const inspect=[];
fs.mkdirSync('build/stage-editor',{recursive:true});
for(const name of [...Stage.options.objective,'custom']){
  const data=Stage.validate(name==='custom'?custom:Stage.create(name));
  const path='build/stage-editor/'+name+'.json';
  fs.writeFileSync(path,JSON.stringify(data));
  inspect.push('--inspect',path);
}
for(const patch of [{slot:23},{environment:'sea',objective:'landing'},{speed:251},
  {formations:{size:[6,2]}},{enemy_waves:[{tick:1,command:3}]},
  {enemy_waves:[{tick:3,formation:1,params:[1,2,3,4,5]}]},
  {events:[{tick:4,command:18}]},{events:[{tick:65535,command:'landing'}]},
  {events:[{tick:0,command:'music_transition',params:[1,0,3]}]},
  {scenery_patterns:[{...pattern,objects:{}}]}])
  assert.throws(()=>Stage.validate({...combat,...patch}));
execFileSync('build/custom_stage_rom_regression',inspect);
console.log('Stage editor passed',files.length,'bundled files, four templates, painted stage and invalid inputs');
