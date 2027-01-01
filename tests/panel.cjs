// Execute the actual LuCI view and its event handlers with fixture RPCs.
const assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path');
const source=fs.readFileSync(path.join(__dirname,'../openwrt/root/www/luci-static/resources/view/e5-sip/gateway.js'),'utf8');
class Element {
 constructor(tag,attrs={},children=[]) {
  this.tag=tag;this.attrs=attrs||{};this.children=[];this.value=String(this.attrs.value??'');this.checked=false;this.hidden=Object.hasOwn(this.attrs,'hidden');this.disabled=Object.hasOwn(this.attrs,'disabled');this.listeners={};
  this.classList={toggle:(name,on)=>{const classes=new Set((this.attrs.class||'').split(/\s+/).filter(Boolean));if(on)classes.add(name);else classes.delete(name);this.attrs.class=[...classes].join(' ');}};this.replaceChildren(children);
 }
 setAttribute(key,value){this.attrs[key]=value;}
 addEventListener(key,fn){(this.listeners[key]||=[]).push(fn);}
 appendChild(child){this.children.push(child);child.parent=this;return child;}
 replaceChildren(children){this.children=[children].flat(Infinity).filter(v=>v!=null);}
 dispatch(key){if(this.attrs[key])this.attrs[key].call(this,{target:this});for(const fn of this.listeners[key]||[])fn.call(this,{target:this});}
 select(){}
 remove(){if(this.parent)this.parent.children=this.parent.children.filter(n=>n!==this);}
}
// LuCI converts null entries inside a children array into text nodes.
const E=(tag,attrs,children)=>new Element(tag,attrs,Array.isArray(children)?children.map(child=>child===null?'null':child):children);
const walk=node=>node instanceof Element?[node,...node.children.flatMap(walk)]:[];
const text=node=>node instanceof Element?node.children.map(text).join(''):String(node??'');
const nodes=(node,tag)=>walk(node).filter(n=>n.tag===tag);
const click=(node,label)=>{const b=nodes(node,'button').find(n=>text(n)===label||n.attrs['aria-label']===label);assert.ok(b,'Missing button: '+label);assert.ok(!b.disabled,'Disabled button: '+label);b.dispatch('click');};
const clone=value=>JSON.parse(JSON.stringify(value));
const settle=async()=>{for(let i=0;i<12;i++)await new Promise(resolve=>setImmediate(resolve));};
function fixture(){
 const f={calls:[],forms:[],polls:[],failures:{},modal:null};
 f.cfg={enabled:true,listen:'192.168.77.1:5070',advertise_ip:'192.168.77.2',realm:'fixture.local',accounts:[]};
 f.status={running:true,backend:'pro',voice_ready:true,audio_ready:true,registrations:[],sms:{},listen:f.cfg.listen,realm:f.cfg.realm,advertise_ip:f.cfg.advertise_ip};
 const ui={showModal:(title,body,css)=>{f.modal=E('div',{class:css},body);f.forms.push({title,body:f.modal});return f.modal;},hideModal:()=>{f.modal=null;}};
 const rpc={declare:({method})=>async(...args)=>{
  f.calls.push({method,args});if(f.failures[method])throw new Error('fixture RPC failure');
  if(method==='config')return clone(f.cfg);if(method==='status')return clone(f.status);
  if(method==='yak_settings')return {accounts:f.cfg.accounts.map(a=>({username:a.username,slot:a.sim,incoming:a.enabled&&a.incoming,...f.yak}))};
  if(method==='yak_save')f.yak=args[3] ? {} : {enabled:args[1],token_set:!!args[2]||!!f.yak?.token_set,mode:args[4],url:args[5],key_set:!!args[6],ready:true};
  if(method==='yak_qr')return {png:'data:image/png;base64,yakfixture'};
  if(method==='addresses')return {addresses:[{interface:'br-lan',address:'192.168.77.1'}]};
  if(method==='account'){let a=f.cfg.accounts.find(a=>a.username===args[0]);const fresh=!a;if(!a){a={username:args[0]};f.cfg.accounts.push(a);}Object.assign(a,{enabled:args[2],incoming:args[3],sim:args[4]});return {ok:true,...(fresh&&!args[1]?{password:'generated-fixture-password'}:{})};}
  if(method==='delete')f.cfg.accounts=f.cfg.accounts.filter(a=>a.username!==args[0]);
  if(method==='rotate')return {ok:true,password:'rotated-fixture-password'};
  if(method==='provision')return {http_origin:Object.hasOwn(f,'httpOrigin')?f.httpOrigin:'http://router.lan:8080',url:'http://router.lan/cgi-bin/e5-sip-provision?token=fixture',png:'data:image/png;base64,fixture',expires:new Date((Date.parse(f.status.server_time)||Date.now())+300000).toISOString()};
  if(method==='save'){
   const restart_required=f.cfg.enabled!==args[0]||f.cfg.listen!==args[1]||f.cfg.realm!==args[2]||f.cfg.advertise_ip!==args[3];
   Object.assign(f.cfg,{enabled:args[0],listen:args[1],realm:args[2],advertise_ip:args[3]});
   if(args.length>4)f.cfg.mute_e5_receiver=args[4];
   return {ok:true,restart_required};
  }
  if(method==='service'){f.status.running=args[0]!=='stop';if(f.status.running)Object.assign(f.status,{listen:f.cfg.listen,realm:f.cfg.realm,advertise_ip:f.cfg.advertise_ip});}
  return {ok:true};
 }};
 const L={url:p=>'/cgi-bin/luci/'+p,resource:p=>'/luci-static/resources/'+p,bind:(fn,context)=>fn.bind(context)};
 f.document={hidden:false,body:E('body'),execCommand:()=>true};
 f.window={location:{origin:'http://router.lan:8080'},navigator:{clipboard:{writeText:async value=>{f.copied=value;}}}};
 const shared=fs.readFileSync(path.join(__dirname,'../openwrt/root/www/luci-static/resources/e5-sip/ui.js'),'utf8');
 const sipui=new Function('baseclass','ui','E','L',shared)({extend:x=>x},ui,E,L);
 f.panel=new Function('sipui','view','rpc','ui','poll','dom','L','E','_','window','document',source)(sipui,{extend:x=>x},rpc,ui,{add:fn=>f.polls.push(fn)},{content:(n,c)=>n.replaceChildren(c)},L,E,s=>s,f.window,f.document);
 f.render=async()=>{f.root=f.panel.render(await f.panel.load());return f;};f.invokeCount=m=>f.calls.filter(c=>c.method===m).length;return f;
}
(async()=>{
 const f=await fixture().render(),p=f.panel;
 assert.equal(p.settingsFields.receiver,null,'Pro showed the E5 receiver setting');
 assert.ok(!text(p.panes.settings).includes('null'),'unsupported setting rendered a null text node');
 assert.ok(text(p.panes.settings).includes('Prefer HD calls'));
 p.update({...f.status,bridge:{account:'phone',active:false,sim:0}});
 assert.ok(!text(p.activity).includes('null'),'unsampled capture rate rendered a null text node');
 p.update({...f.status,bridge:{account:'phone',active:true,sim:0,capture_rate:16000}});
 assert.ok(text(p.activity).includes('16 kHz'));
 p.update(f.status);
 p.manualAccount({username:'disabled',enabled:false});
 assert.ok(!text(f.modal).includes('null'),'disabled account rendered a null text node');
 click(f.modal,'Close');
 const e5=fixture();e5.status.backend='';e5.status.e5_receiver_mute_supported=true;await e5.render();
 assert.ok(text(e5.panel.panes.settings).includes('Mute the E5 earpiece during SIP calls'));
 assert.equal(e5.panel.settingsFields.receiver.checked,false);
 e5.panel.settingsFields.receiver.checked=true;
 e5.panel.settingsFields.receiver.dispatch('change');
 await e5.panel.refresh();
 assert.equal(e5.panel.settingsFields.receiver.checked,true,'refresh overwrote an unsaved receiver setting');
 await e5.panel.saveSettings(false);
 assert.equal(e5.cfg.mute_e5_receiver,true);
 assert.equal(e5.panel.restartRequired,false);
 assert.equal(e5.invokeCount('service'),0);
 assert.equal(p.cards.children.length,4);assert.equal(p.accountLabel(0),'Slot 0 (IMEI1)');assert.equal(p.accountLabel(1),'Slot 1 (IMEI2)');assert.equal(p.accountLabel(2),'Unknown slot');p.backend='e5';assert.equal(p.accountLabel(1),'Slot 1 (IMEI2)');p.backend='pro';assert.ok(text(f.root).includes('Connect your first client'));assert.equal(f.polls.length,1);
 assert.ok(text(p.cards).includes('Device media profile is enabled.'));assert.ok(!text(p.cards).includes('acceptance is pending'),'ready audio retained stale trial notice');p.update({...f.status,audio_ready:false,audio_reason:'voice_pcm_endpoints_missing'});assert.ok(text(p.cards).includes('The voice playback or capture endpoint is missing.'),'trial flag hid the actual audio failure');p.update(f.status);
 click(f.root,'Clients');assert.equal(p.panes.overview.hidden,true);assert.equal(p.panes.clients.hidden,false);assert.equal(p.tabs.clients.attrs['aria-selected'],'true');
 p.editAccount();let inputs=nodes(f.modal,'input');assert.equal(inputs.find(n=>n.attrs.type==='text').disabled,false,'new account name was disabled by a false HTML attribute');inputs.find(n=>n.attrs.type==='text').value='bad name';click(f.modal,'Save');await settle();
 assert.equal(f.invokeCount('account'),0);assert.ok(text(f.modal).includes('unique account name'));
 inputs.find(n=>n.attrs.type==='text').value='phone';inputs.find(n=>n.attrs.type==='password').value='valid-password-1234';nodes(f.modal,'select')[0].value='1';
 f.failures.account=true;click(f.modal,'Save');await settle();assert.ok(text(f.modal).includes('fixture RPC failure'));assert.equal(nodes(f.modal,'input').find(n=>n.attrs.type==='text').value,'phone');assert.equal(nodes(f.modal,'select')[0].value,'1');
 f.failures.account=false;click(f.modal,'Save');await settle();assert.deepEqual(f.calls.filter(c=>c.method==='account').at(-1).args,['phone','valid-password-1234',true,true,1]);assert.ok(text(p.accounts).includes('Slot 1 (IMEI2)'));assert.equal(p.cfg.accounts[0].sim,1);
 f.status.registrations=[{username:'phone',endpoint:'192.168.77.20:5000',transport:'udp',expires:new Date(Date.now()+60000).toISOString()}];await p.refresh();
 assert.ok(text(p.accounts).includes('UDP · 192.168.77.20:5000'));p.accountFilter.value='offline';p.accountFilter.dispatch('change');assert.ok(text(p.accounts).includes('No matching accounts.'));
 p.accountFilter.value='all';p.accountSearch.value='missing';p.accountSearch.dispatch('input');assert.ok(text(p.accounts).includes('No matching accounts.'));p.accountSearch.value='';p.accountSearch.dispatch('input');
 assert.deepEqual(Object.keys(p.tabs),['overview','clients','settings','yak','help']);
 click(p.accounts,'Scan to bind');assert.equal(nodes(f.modal,'button').filter(n=>n.attrs.class.includes('e5sip-client-choice')).length,2);
 click(f.modal,'YakPhone');await settle();assert.ok(text(f.modal).includes('contains your SIP password'));assert.equal(f.invokeCount('provision'),0);
 assert.deepEqual(f.calls.filter(c=>c.method==='yak_qr').at(-1).args,['phone','UDP']);assert.ok(nodes(f.modal,'img').some(n=>n.attrs.src==='data:image/png;base64,yakfixture'));assert.equal(nodes(f.modal,'input').filter(n=>n.attrs.type==='password').length,0);
 const yakTransport=nodes(f.modal,'select')[0];yakTransport.value='TCP';yakTransport.dispatch('change');await settle();assert.deepEqual(f.calls.filter(c=>c.method==='yak_qr').at(-1).args,['phone','TCP']);
 click(f.modal,'Yak push');await settle();assert.equal(p.panes.yak.hidden,false);assert.equal(nodes(p.panes.yak,'select')[0].value,'phone');
 let yakEnabled=nodes(p.panes.yak,'input').find(n=>n.attrs.type==='checkbox');assert.equal(yakEnabled.checked,false);yakEnabled.checked=true;
 p.yakToken.value='fixture-token';click(p.panes.yak,'Save');await settle();assert.deepEqual(f.calls.filter(c=>c.method==='yak_save').at(-1).args,['phone',true,'fixture-token',false,'hosted','','']);assert.equal(p.yakToken.value,'');
 click(p.panes.yak,'Send test push');assert.equal(f.invokeCount('yak_test'),0);click(f.modal,'Send test push');await settle();assert.equal(f.invokeCount('yak_test'),1);
 let yakMode=nodes(p.panes.yak,'select')[1];assert.deepEqual(nodes(yakMode,'option').map(n=>n.value),['hosted','self_hosted','fallback']);
 yakMode.value='fallback';yakMode.dispatch('change');nodes(p.panes.yak,'input').find(n=>n.attrs.type==='text').value='http://127.0.0.1:8787';p.yakKey.value='fixture-key';
 click(p.panes.yak,'Save');await settle();assert.deepEqual(f.calls.filter(c=>c.method==='yak_save').at(-1).args,['phone',true,'',false,'fallback','http://127.0.0.1:8787','fixture-key']);assert.equal(p.yakKey.value,'');
 click(p.panes.yak,'Clear push settings');await settle();assert.deepEqual(f.calls.filter(c=>c.method==='yak_save').at(-1).args,['phone',false,'',true,'fallback','http://127.0.0.1:8787','']);
 click(f.root,'Clients');click(p.accounts,'Scan to bind');click(f.modal,'Linphone');await settle();assert.deepEqual(f.calls.filter(c=>c.method==='provision').at(-1).args,['phone','http://router.lan:8080','']);assert.ok(nodes(f.modal,'img').some(n=>n.attrs.src==='data:image/png;base64,fixture'));assert.ok(text(f.modal).includes('Code expires in'));
 click(f.modal,'Copy link');await settle();assert.ok(f.copied.includes('cgi-bin/e5-sip-provision?token=fixture'));p.binding.expires=Date.now()-1000;p.updateBinding();assert.ok(text(f.modal).includes('Code expired.'));
 click(f.modal,'Generate again');await settle();assert.equal(f.invokeCount('provision'),2);click(f.modal,'Revoke code');await settle();assert.deepEqual(f.calls.filter(c=>c.method==='revoke').at(-1).args,['phone']);assert.equal(p.binding,null);
 p.cfg.accounts.push({username:'other-slot',sim:0,enabled:true,incoming:true},{username:'same-slot',sim:1,enabled:true},{username:'disabled-slot',sim:0,enabled:false});
 await p.bindAccount(p.cfg.accounts[0]);await settle();let pair=nodes(f.modal,'select').find(n=>n.attrs['aria-label']==='Also bind another slot');assert.ok(pair);assert.deepEqual(nodes(pair,'option').map(n=>n.attrs.value),['','other-slot']);pair.value='other-slot';pair.dispatch('change');await settle();assert.deepEqual(f.calls.filter(c=>c.method==='provision').at(-1).args,['phone','http://router.lan:8080','other-slot']);assert.ok(text(f.modal).includes('scan this code once'));click(f.modal,'Generate again');await settle();assert.equal(f.calls.filter(c=>c.method==='provision').at(-1).args[2],'other-slot','regeneration lost the companion account');pair=nodes(f.modal,'select').find(n=>n.attrs['aria-label']==='Also bind another slot');pair.value='';pair.dispatch('change');await settle();assert.equal(f.calls.filter(c=>c.method==='provision').at(-1).args[2],'');p.cfg.accounts=p.cfg.accounts.filter(a=>a.username==='phone');
 const secure=await fixture().render();secure.window.location.origin='https://router.lan:8443';secure.panel.cfg.accounts=[{username:'secure-zero',sim:0,enabled:true},{username:'secure-one',sim:1,enabled:true}];await secure.panel.bindAccount(secure.panel.cfg.accounts[0],'secure-one');let transport=nodes(secure.modal,'select').find(n=>n.attrs['aria-label']==='Download transport');assert.ok(transport);assert.equal(transport.value,'http://router.lan:8080','did not default to discovered HTTP listener');assert.deepEqual(secure.calls.filter(c=>c.method==='provision').at(-1).args,['secure-zero','http://router.lan:8080','secure-one']);transport.value='https://router.lan:8443';transport.dispatch('change');await settle();click(secure.modal,'Generate again');await settle();assert.deepEqual(secure.calls.filter(c=>c.method==='provision').at(-1).args,['secure-zero','https://router.lan:8443','secure-one'],'explicit HTTPS choice was lost');transport=nodes(secure.modal,'select').find(n=>n.attrs['aria-label']==='Download transport');transport.value='http://router.lan:8080';transport.dispatch('change');await settle();assert.deepEqual(secure.calls.filter(c=>c.method==='provision').at(-1).args,['secure-zero','http://router.lan:8080','secure-one']);click(secure.modal,'Generate again');await settle();assert.deepEqual(secure.calls.filter(c=>c.method==='provision').at(-1).args,['secure-zero','http://router.lan:8080','secure-one']);assert.ok(text(secure.modal).includes('without encryption'));
 for(const httpOrigin of ['', 'http://other-router.lan:8080','http://name:password@router.lan:8080']){const unavailable=await fixture().render();unavailable.window.location.origin='https://router.lan:8443';unavailable.httpOrigin=httpOrigin;await unavailable.panel.bindAccount({username:'secure-zero',sim:0,enabled:true});assert.equal(unavailable.invokeCount('provision'),1);assert.equal(unavailable.calls.filter(c=>c.method==='provision').at(-1).args[1],'https://router.lan:8443','used an unavailable or foreign HTTP listener');}
 p.manualAccount(p.cfg.accounts[0]);assert.ok(nodes(f.modal,'input').some(n=>n.value==='192.168.77.2:5070'));assert.ok(nodes(f.modal,'input').some(n=>n.value==='sip:phone@192.168.77.2:5070'));assert.equal(nodes(f.modal,'input').filter(n=>n.attrs.type==='password').length,0);
 p.confirmAccount(p.cfg.accounts[0],'rotate');assert.equal(f.invokeCount('rotate'),0);click(f.modal,'Cancel');assert.equal(f.modal,null);
 p.confirmAccount(p.cfg.accounts[0],'rotate');click(f.modal,'Reset password');await settle();assert.equal(f.invokeCount('rotate'),1);assert.equal(nodes(f.modal,'input')[0].value,'rotated-fixture-password');click(f.modal,'Close');assert.ok(!text(f.root).includes('rotated-fixture-password'));
 p.settingsFields.listen.value='192.168.77.1:5080';p.settingsFields.listen.dispatch('input');await f.polls[0]();assert.equal(p.settingsFields.listen.value,'192.168.77.1:5080');await p.refresh();assert.equal(p.settingsFields.listen.value,'192.168.77.1:5080');assert.equal(p.settingsDirty,true);
 f.status.bridge={account:'phone',active:true,sim:1};await p.refresh();p.saveSettings(true);assert.equal(f.invokeCount('save'),0);click(f.modal,'Save and restart');await settle();assert.equal(f.invokeCount('save'),1);assert.equal(f.invokeCount('service'),1);assert.equal(p.settingsDirty,false);assert.equal(p.restartRequired,false);
 f.failures.status=true;await f.polls[0]();assert.equal(p.connectionError.hidden,false);assert.ok(text(p.activity).includes('phone'));await f.polls[0]();assert.equal(nodes(f.root,'div').filter(n=>n===p.connectionError).length,1);
 f.document.hidden=true;const before=f.invokeCount('status');await f.polls[0]();assert.equal(f.invokeCount('status'),before);f.document.hidden=false;f.failures.status=false;await f.polls[0]();assert.equal(p.connectionError.hidden,true);
 p.unbindAccount(p.cfg.accounts[0]);assert.ok(text(f.modal).includes('active gateway call will end'));click(f.modal,'Unbind client');await settle();assert.deepEqual(f.calls.filter(c=>c.method==='account').at(-1).args,['phone','',false,true,1]);assert.equal(p.cfg.accounts[0].enabled,false);
 p.status={...p.status,audio_ready:false,audio_reason:'pro_audio_existing_dsp_unresponsive\npro_audio_control_failed'};p.update(p.status);assert.ok(text(p.cards).includes('The audio DSP has not answered its initialization handshake.'));
 p.status.audio_reason='fixture_actual_audio_failure';p.update(p.status);assert.ok(text(p.cards).includes('fixture_actual_audio_failure'));
 p.deleteAccount(p.cfg.accounts[0]);click(f.modal,'Delete account');await settle();assert.equal(p.cfg.accounts.length,0);assert.ok(f.forms.every(form=>form.body.attrs.class.split(/\s+/).includes('e5sip-modal')));
 // The backend is authoritative for registration validity. Browser and
 // device wall clocks may differ in either direction, including older APIs.
 for(const skew of [-6*3600000,6*3600000]) {
  const clock=fixture(),serverNow=Date.now()+skew;
  clock.cfg.accounts=[{username:'clock-phone',enabled:true,incoming:true,sim:0}];
  clock.status.server_time=new Date(serverNow).toISOString();
  clock.status.registrations=[{username:'clock-phone',endpoint:'192.168.77.20:5000',transport:'udp',expires:new Date(serverNow+300000).toISOString()}];
  await clock.render();assert.ok(text(clock.panel.cards).includes('1 / 1'));assert.ok(text(clock.panel.accounts).includes('Registered'));assert.ok(text(clock.panel.accounts).includes('min'));
  await clock.panel.bindAccount(clock.cfg.accounts[0]);assert.ok(text(clock.modal).includes('Code expires in'));assert.ok(!text(clock.modal).includes('Code expired.'));
  const browserNow=Date.now;Date.now=()=>browserNow()+24*3600000;
  try {assert.ok(Math.abs(clock.panel.deviceNow()-serverNow)<5000);clock.panel.updateBinding();assert.ok(!text(clock.modal).includes('Code expired.'));} finally {Date.now=browserNow;}
  clock.status.registrations=[];await clock.panel.refresh();assert.ok(text(clock.panel.cards).includes('0 / 1'));assert.ok(text(clock.panel.accounts).includes('Not registered'));
 }
 const legacy=fixture();legacy.status.registrations=[{username:'phone',expires:'2000-01-01T00:00:00Z'}];await legacy.render();assert.ok(text(legacy.panel.cards).includes('1 / 0'),'old backend registration list was re-filtered by browser time');
 console.log('PASS: LuCI tabs, form error/retry, modem slots, account filters, QR expiry/regeneration/revocation, manual details, password confirmation, unsaved settings, active-call confirmation, RPC failure recovery, hidden-page pause, unbind/delete');
})().catch(error=>{console.error(error);process.exitCode=1;});
