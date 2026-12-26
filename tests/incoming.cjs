const assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path');
const source=fs.readFileSync(path.join(__dirname,'../openwrt/root/www/luci-static/resources/e5-sip/incoming.js'),'utf8');
class Element{
 constructor(tag){this.tag=tag;this.children=[];this.attrs={};this.dataset={};this.style={};this.textContent='';}
 append(...children){children.forEach(c=>this.appendChild(c));}appendChild(child){this.children.push(child);child.parent=this;return child;}
 setAttribute(k,v){this.attrs[k]=v;}remove(){if(this.parent)this.parent.children=this.parent.children.filter(c=>c!==this);this.parent=null;}
 get isConnected(){return this.tag==='body'||this.tag==='head'||!!this.parent?.isConnected;}
}
class Broadcast{
 static channels=new Set();constructor(name){this.name=name;Broadcast.channels.add(this);}
 postMessage(data){if(this.closed)throw Error('closed channel');for(const peer of Broadcast.channels)if(peer!==this&&peer.name===this.name)queueMicrotask(()=>{if(!peer.closed)peer.onmessage?.({data});});}
 close(){this.closed=true;Broadcast.channels.delete(this);}
}
const pause=ms=>new Promise(resolve=>setTimeout(resolve,ms));
const state={ready:true,can_answer:true,can_reject:true,calls:[{id:'pro-call-test',slot:1,number:'<img src=x onerror=alert(1)>',name:'<b>Local contact</b>'}]};
function fixture({lang='en',htmlLang='',bodyClass='',browserLang='',session='a'.repeat(32),protocol='http:',shared=false,status=200}={}){
 const f={rpc:[],requests:[],controllers:[],handlers:{}};
 const document={documentElement:{lang:htmlLang},head:new Element('head'),body:new Element('body'),createElement:tag=>new Element(tag)};
 document.body.className=bodyClass;
 const rpc={declare:({method})=>async(...args)=>{f.rpc.push({method,args});return method==='incoming_prepare'?{ok:true,ticket:'b'.repeat(64),https_port:'8443'}:{ok:true};}};
 const url=new URL(protocol+'//router.lan:8080/cgi-bin/luci/admin/status/overview');
 const window={navigator:{language:browserLang},location:{href:url.href,hostname:url.hostname,assign:value=>f.redirect=value},AbortController,
  addEventListener:(name,fn)=>f.handlers[name]=fn,setTimeout:(fn,ms)=>{const h=setTimeout(fn,ms);h.unref();return h;},clearTimeout,
  fetch:async(url,options)=>{f.requests.push({url,options});if(status!==200)return new Response('',{status});
   const body=new ReadableStream({start(controller){f.controllers.push(controller);options.signal.addEventListener('abort',()=>{try{controller.close();}catch{}});controller.enqueue(new TextEncoder().encode('event: incoming\ndata: '+JSON.stringify(state)+'\n\n'));}});
   return new Response(body,{status:200});
  }};
 if(shared)window.BroadcastChannel=Broadcast;
 const L={env:{lang,sessionid:session,cgi_base:'/cgi-bin'},url:p=>'/cgi-bin/luci/'+p};
 f.app=new Function('baseclass','rpc','window','document','L',source)({extend:o=>o},rpc,window,document,L);Object.assign(f,{window,document});
 return f;
}
(async()=>{
 const guest=fixture({session:'0'.repeat(32)});guest.app.start();await pause(5);assert.equal(guest.requests.length,0,'logged-out page subscribed');
 for(const lang of ['en','zh-cn','tr']){
  const f=fixture({lang});f.app.start();await pause(5);assert.equal(f.requests.length,1);assert.equal(f.requests[0].options.headers.Authorization,'Bearer '+'a'.repeat(32));assert.ok(!f.requests[0].url.includes('a'.repeat(32)),'session leaked into URL');
  const card=[...f.app.cards.values()][0];assert.ok(card);assert.equal(card.number.textContent,state.calls[0].number);assert.equal(card.number.children.length,0,'caller became HTML');
  assert.equal(card.name.textContent,state.calls[0].name);assert.equal(card.name.children.length,0,'contact name became HTML');assert.equal(card.name.hidden,false);
  assert.equal(card.answer.textContent,lang==='zh-cn'?'接听':lang==='tr'?'Yanıtla':'Answer');
  assert.equal(card.root.attrs.role,'alertdialog');assert.equal(f.rpc.length,0,'global view opened microphone or dialed');
  await f.app.handle(card,true);assert.deepEqual(f.rpc[0],{method:'incoming_prepare',args:['pro-call-test',1]});assert.ok(f.redirect.startsWith('https://router.lan:8443/cgi-bin/luci/admin/services/e5-sip/phone#e5sip-answer='));assert.ok(!f.redirect.includes('pro-call-test'));f.app.stop();f.app.stop();
 }
 for(const [options,expected] of [
  [{lang:null,htmlLang:'zh-cn',browserLang:'en-US'},['来电','接听','挂断','槽位 1（IMEI2）']],
  [{lang:null,htmlLang:'zh_Hans'},['来电','接听','挂断','槽位 1（IMEI2）']],
  [{lang:'en',htmlLang:'zh-CN'},['来电','接听','挂断','槽位 1（IMEI2）']],
  [{lang:'zh-cn',htmlLang:'tr'},['Gelen arama','Yanıtla','Kapat','Yuva 1 (IMEI2)']],
  [{lang:'zh-cn',htmlLang:'en'},['Incoming call','Answer','Hang up','Slot 1 (IMEI2)']],
  [{lang:null,bodyClass:'theme-test lang_zh_cn menu'},['来电','接听','挂断','槽位 1（IMEI2）']],
  [{lang:null,browserLang:'tr-TR'},['Gelen arama','Yanıtla','Kapat','Yuva 1 (IMEI2)']],
  [{lang:null,htmlLang:'auto',browserLang:'zh-CN'},['来电','接听','挂断','槽位 1（IMEI2）']],
  [{lang:'zh-cn',htmlLang:'de'},['Incoming call','Answer','Hang up','Slot 1 (IMEI2)']],
 ]){
  const f=fixture(options);f.app.start();await pause(5);const card=[...f.app.cards.values()][0];
  assert.deepEqual([card.root.attrs['aria-label'],card.answer.textContent,card.reject.textContent,card.slot.textContent],expected,'resolved LuCI page language ignored');f.app.stop();
 }
 const f=fixture();f.app.start();await pause(5);f.app.paint({...state,can_answer:false,can_reject:false});let card=[...f.app.cards.values()][0];assert.ok(card.answer.disabled&&card.reject.disabled);await f.app.handle(card,false);assert.equal(f.rpc.length,0);
 f.app.paint(state);await f.app.handle(card,false);assert.deepEqual(f.rpc[0],{method:'incoming_reject',args:['pro-call-test',1]});assert.ok(!card.root.isConnected);f.app.paint({...state,calls:[]});assert.equal(f.app.cards.size,0);f.app.stop();
 const restored=fixture();restored.app.start();await pause(5);restored.handlers.pagehide();restored.handlers.pageshow({persisted:true});await pause(5);assert.equal(restored.requests.length,2,'browser back-cache did not restore incoming alerts');assert.equal(restored.app.cards.size,1);restored.app.stop();
 const expired=fixture();expired.app.start();await pause(5);expired.controllers[0].enqueue(new TextEncoder().encode('event: expired\ndata: {}\n\n'));await pause(5);assert.ok(expired.app.stopped);assert.ok(!expired.app.root.isConnected);
 const denied=fixture({status:401});denied.app.start();await pause(5);assert.ok(denied.app.stopped);assert.equal(denied.requests.length,1);
 const disconnected=fixture();disconnected.app.start();await pause(5);disconnected.controllers[0].close();await pause(5);assert.ok([...disconnected.app.cards.values()][0].message.textContent.includes('Reconnecting'));disconnected.app.paint(state);assert.equal([...disconnected.app.cards.values()][0].message.textContent,'');disconnected.app.stop();
 const leader=fixture({shared:true});leader.app.start();await pause(145);assert.equal(leader.requests.length,1);
 const follower=fixture({shared:true});follower.app.start();await pause(145);assert.equal(follower.requests.length,0,'second tab consumed another CGI stream');assert.equal(follower.app.cards.size,1,'follower missed global incoming state');
 leader.app.stop();await pause(145);assert.equal(follower.requests.length,1,'closed leader was not replaced');follower.app.stop();
 assert.equal(Broadcast.channels.size,0,'page disposal leaked shared event clients');
 console.log('PASS global incoming: login/ACL boundaries, text-only caller, all slots, HTTPS handoff, decline, expiry, translations, multi-tab stream sharing and leader replacement');
})().catch(e=>{console.error(e);process.exitCode=1;});
