const assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path');
class Element {
 constructor(tag,attrs={},children=[]){this.tag=tag;this.attrs=attrs||{};this.children=[];this.value=String(this.attrs.value??'');this.href=this.attrs.href;this.checked=false;this.hidden=Object.hasOwn(this.attrs,'hidden');this.disabled=!!this.attrs.disabled;this.listeners={};this.classList={toggle:(c,on)=>{const a=new Set((this.attrs.class||'').split(/\s+/));if(on)a.add(c);else a.delete(c);this.attrs.class=[...a].join(' ');}};this.replaceChildren(children);}
 replaceChildren(c){this.children=[c].flat(Infinity).filter(x=>x!=null);}appendChild(n){this.children.push(n);n.parent=this;return n;}addEventListener(k,f){(this.listeners[k]??=[]).push(f);}dispatch(k){this.attrs[k]?.call(this,{target:this});for(const fn of this.listeners[k]||[])fn.call(this,{target:this});}click(){this.dispatch('click');}remove(){if(this.parent)this.parent.children=this.parent.children.filter(n=>n!==this);}
}
const E=(...a)=>new Element(...a),walk=n=>n instanceof Element?[n,...n.children.flatMap(walk)]:[],text=n=>n instanceof Element?n.children.map(text).join(''):String(n??'');
const click=(root,label)=>{const n=walk(root).find(n=>n.tag==='button'&&text(n)===label);assert.ok(n,'missing '+label);assert.ok(!n.disabled,'disabled '+label);n.click();};
const settle=async()=>{for(let i=0;i<20;i++)await new Promise(setImmediate);};
function fixture(){
 const f={calls:[],state:{enabled:false,keys:[]},modal:null,blob:null};let revision=0;
 const ui={showModal:(title,body)=>{f.title=title;f.modal=E('div',{},body);},hideModal:()=>{f.modal=null;}};
 const rpc={declare:({method})=>async(...args)=>{f.calls.push({method,args});if(f.fail)throw Error('fixture failure');switch(method){
  case 'api_status':return JSON.parse(JSON.stringify(f.state));
  case 'api_settings':f.state.enabled=args[0];break;
  case 'api_key_create':f.state.keys.push({id:'a'.repeat(32),name:args[0],scopes:args[1],slots:args[2],expires:args[3]||null,enabled:true,created:'2026-11-09T00:00:00Z'});return{ok:true,token:'e5api_fixture_secret_1'};
  case 'api_key_edit':Object.assign(f.state.keys[0],{name:args[1],scopes:args[2],slots:args[3],expires:args[4]||null});break;
  case 'api_key_update':f.state.keys[0].enabled=args[1];break;
  case 'api_key_rotate':return{ok:true,token:'e5api_rotated_secret_'+(++revision)};
  case 'api_key_delete':f.state.keys=[];break;
  default:throw Error('unexpected method '+method);
 }return{ok:true};}};
 const document={body:E('body')};const window={location:{href:'https://fixture.local/cgi-bin/luci/admin/services/e5-sip/api'},navigator:{clipboard:{writeText:async value=>{f.copied=value;}}},URL:{createObjectURL:blob=>{f.blob=blob;return'blob:fixture';},revokeObjectURL:()=>{}},setTimeout:(fn,ms)=>{const t=setTimeout(fn,ms);t.unref();return t;},fetch:async()=>({ok:true,json:async()=>JSON.parse(fs.readFileSync(path.join(__dirname,'../internal/openapi/openapi.json'),'utf8'))})};
 const L={bind:(fn,self)=>fn.bind(self),resource:p=>'/luci-static/resources/'+p};
 const sipui=new Function('baseclass','ui','E','L',fs.readFileSync(path.join(__dirname,'../openwrt/root/www/luci-static/resources/e5-sip/ui.js'),'utf8'))({extend:v=>v},ui,E,L);
 const source=fs.readFileSync(path.join(__dirname,'../openwrt/root/www/luci-static/resources/view/e5-sip/api.js'),'utf8');
 f.page=new Function('view','rpc','ui','dom','sipui','L','E','_','window','document',source)({extend:v=>v},rpc,ui,{content:(n,v)=>n.replaceChildren(v)},sipui,L,E,s=>s,window,document);f.root=f.page.render();return f;
}
(async()=>{
 const f=fixture(),p=f.page;await settle();assert.equal(p.enabled.checked,false);assert.ok(text(f.root).includes('No API keys.'));
 click(f.root,'Create API key');assert.equal(f.title,'Create API key');click(f.modal,'Save');await settle();assert.equal(f.calls.filter(v=>v.method==='api_key_create').length,0);
 const inputs=walk(f.modal).filter(n=>n.tag==='input');inputs.find(n=>n.attrs.type==='text').value='AI fixture';inputs.find(n=>n.attrs.type==='datetime-local').value='1970-01-01T00:00';click(f.modal,'Save');await settle();assert.equal(f.calls.filter(v=>v.method==='api_key_create').length,0);
 inputs.find(n=>n.attrs.type==='datetime-local').value='';click(f.modal,'Save');await settle();assert.equal(f.state.enabled,false,'creating key enabled API');assert.equal(f.title,'Save this API key');
 const created=f.calls.find(v=>v.method==='api_key_create').args;assert.deepEqual(created[2],[0]);assert.ok(created[1].every(v=>v.endsWith('.read')),'default key can write');assert.equal(created[3],'');
 click(f.modal,'Copy key');await settle();assert.equal(f.copied,'e5api_fixture_secret_1');click(f.modal,'Close');assert.ok(!text(f.root).includes('e5api_fixture_secret_1'));assert.ok(!JSON.stringify(f.state).includes('e5api_fixture_secret_1'));
 p.enabled.checked=true;p.enabled.dispatch('change');await settle();assert.equal(f.state.enabled,true);
 p.enabled.checked=false;p.enabled.dispatch('change');assert.equal(f.title,'Disable Open API?');click(f.modal,'Cancel');assert.equal(p.enabled.checked,true);assert.equal(f.state.enabled,true);
 click(f.root,'Edit');let fields=walk(f.modal).filter(n=>n.tag==='input');fields.find(n=>n.attrs.type==='text').value='Edited app';click(f.modal,'Save');await settle();assert.equal(f.state.keys[0].name,'Edited app');
 click(f.root,'Rotate key');click(f.modal,'Continue');await settle();assert.equal(f.title,'Save this API key');click(f.modal,'Close');
 click(f.root,'Documentation');const docs=walk(f.root).find(n=>(n.attrs.class||'').includes('e5sip-api-docs'));assert.equal(docs.hidden,false);click(f.root,'Download OpenAPI schema');await settle();const schema=JSON.parse(await f.blob.text());assert.equal(schema.servers[0].url,'https://fixture.local/cgi-bin/e5-sip-api');assert.ok(!JSON.stringify(schema).includes('e5api_fixture'));
 click(f.root,'API keys');assert.equal(docs.hidden,true);click(f.root,'Delete');click(f.modal,'Cancel');assert.equal(f.state.keys.length,1);click(f.root,'Delete');click(f.modal,'Continue');await settle();assert.equal(f.state.keys.length,0);
 f.fail=true;await p.refresh();assert.equal(p.enabled.disabled,true);f.fail=false;await p.refresh();assert.equal(p.enabled.disabled,false,'refresh did not recover the toggle');
 console.log('PASS: API key defaults, invalid forms, one-time secrets, enable/disable confirmation, edit/rotate/delete, absolute OpenAPI download, no secret persistence and service recovery.');
})().catch(e=>{console.error(e);process.exitCode=1;});
