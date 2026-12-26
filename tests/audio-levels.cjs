// Execute the production analyser lifecycle with controlled audio samples.
const assert=require('node:assert/strict'),fs=require('node:fs');
const source=fs.readFileSync('openwrt/root/www/luci-static/resources/e5-sip/media.js','utf8');
function fixture(supported=true){
 const state={frames:new Map(),next:0,contexts:[],latest:{},listeners:new Set(),nodes:[]};
 const document={hidden:false,addEventListener:(n,fn)=>state.listeners.add(fn),removeEventListener:(n,fn)=>state.listeners.delete(fn)};
 class Context{
  constructor(){this.state='running';state.contexts.push(this);}
  resume(){state.resumes=(state.resumes||0)+1;this.state='running';return Promise.resolve();}close(){this.state='closed';return Promise.resolve();}
  createMediaStreamSource(stream){const n={stream,closed:false,connect(to){assert.ok(!to.destination,'meter routed audio to speaker');to.sample=stream.sample;},disconnect(){this.closed=true;}};state.nodes.push(n);return n;}
  createAnalyser(){const n={fftSize:0,sample:0,getFloatTimeDomainData(data){data.fill(this.sample);},disconnect(){this.closed=true;}};state.nodes.push(n);return n;}
 }
 const window={AudioContext:supported?Context:null,requestAnimationFrame:fn=>{const id=++state.next;state.frames.set(id,fn);return id;},cancelAnimationFrame:id=>state.frames.delete(id)};
 const media=new Function('baseclass','window','document','L','_',source)({extend:x=>x},window,document,{},s=>s);
 return {state,window,document,levels:media.levels((key,value)=>state.latest[key]=value)};
}
(async()=>{
const f=fixture(),s=f.state,l=f.levels;l.attach('input',{sample:.1});l.attach('output',{sample:.5});l.tick(200);
assert.ok(Math.abs(s.latest.input.db+20)<.01);assert.ok(Math.abs(s.latest.output.db+6.0206)<.01);
l.enable('input',false);assert.equal(s.latest.input.level,0);assert.ok(s.latest.output.level>80,'mic mute affected speaker');
l.enable('output',false);l.enable('input',true);assert.ok(s.latest.input.level>60);assert.equal(s.latest.output.level,0);
const beforeBackground={...s.latest.input};f.document.hidden=true;for(const fn of s.listeners)fn();assert.equal(s.frames.size,0);assert.deepEqual(s.latest.input,beforeBackground,'background tab falsely reported paused audio');
l.context.state='suspended';f.document.hidden=false;for(const fn of s.listeners)fn();await Promise.resolve();assert.equal(l.context.state,'running','returning to the tab did not resume its analyser');assert.equal(s.frames.size,1);assert.ok(s.latest.input.level>60);
const old=s.nodes[0];l.attach('input',{sample:0});assert.ok(old.closed,'replacement leaked old analyser');assert.equal(s.latest.input.level,0);
l.context.state='suspended';l.tick();assert.equal(s.latest.input.running,false);l.context.onstatechange();await Promise.resolve();l.tick();assert.equal(s.latest.input.running,true,'state-change event did not resume its analyser');
l.close();assert.equal(s.frames.size,0);assert.equal(s.listeners.size,0);assert.ok(s.nodes.every(n=>n.closed));assert.equal(s.contexts[0].state,'closed');l.tick();assert.equal(s.frames.size,0);
const no=fixture(false);no.levels.attach('input',{sample:.1});assert.equal(no.state.latest.input.available,false);assert.equal(no.state.frames.size,0);no.levels.close();
console.log('PASS: real analyser sampling, independent gates, signal scaling, background reading retention without media pause, replacement, automatic visibility resume, unsupported-browser fallback and complete cleanup; no sidetone or routing changes.');

})().catch(e=>{console.error(e);process.exitCode=1;});
