'use strict';
'require baseclass';
'require rpc';

var prepare=rpc.declare({object:'e5-sip',method:'incoming_prepare',params:['id','slot'],nobatch:true});
var reject=rpc.declare({object:'e5-sip',method:'incoming_reject',params:['id','slot'],nobatch:true});
// Plugin catalogs are not necessarily loaded on an unrelated LuCI view.
var words={
 'Incoming call':['来电','Gelen arama'],
 'Unknown caller':['未知号码','Bilinmeyen arayan'],
 'Slot 0 (IMEI1)':['槽位 0（IMEI1）','Yuva 0 (IMEI1)'],
 'Slot 1 (IMEI2)':['槽位 1（IMEI2）','Yuva 1 (IMEI2)'],
 'Answer':['接听','Yanıtla'],
 'Hang up':['挂断','Kapat'],
 'Opening web phone…':['正在打开网页电话…','Web telefonu açılıyor…'],
 'Hanging up…':['正在挂断…','Arama sonlandırılıyor…'],
 'Reconnecting incoming notifications…':['正在重新连接来电提醒…','Gelen arama bildirimlerine yeniden bağlanılıyor…'],
 'The call ended or could not be handled.':['来电已结束或暂时无法处理。','Arama sona erdi veya işlenemedi.'],
 'Read-only access':['当前为只读权限','Salt okunur erişim']
};
function language(){
 var html=document.documentElement,body=document.body,match=body&&String(body.className||'').match(/(?:^|\s)lang_([a-z0-9_-]+)(?:\s|$)/i);
 // LuCI themes publish the resolved UI locale on <html>, not L.env.lang.
 var candidates=[html&&html.lang,match&&match[1],L.env.lang,window.navigator&&window.navigator.language];
 for(var i=0;i<candidates.length;i++){var value=String(candidates[i]||'').trim().toLowerCase();if(value&&value!=='auto')return value;}
 return 'en';
}
function t(text){var lang=language();return words[text]?(lang.indexOf('zh')===0?words[text][0]:lang.indexOf('tr')===0?words[text][1]:text):text;}
function node(tag,text,cls){var el=document.createElement(tag);if(text!=null)el.textContent=t(text);if(cls)el.className=cls;return el;}
function checked(value){if(!value||value.error||!value.ok)throw Error('incoming_unavailable');return value;}
function valid(call){return call&&typeof call.id==='string'&&call.id.length>0&&call.id.length<=256&&(call.slot===0||call.slot===1)&&typeof call.number==='string';}

return baseclass.extend({
 start:function(){
  if(this.started)return;
  var sid=L.env.sessionid;
  if(!/^[a-f0-9]{32}$/.test(sid||'')||/^0{32}$/.test(sid)||!window.fetch||!window.AbortController)return;
  this.started=true;this.stopped=false;this.connected=false;this.following=false;this.backoff=1000;this.sid=sid;this.cards=new Map();this.generation=(this.generation||0)+1;
  var self=this;
  try{if(window.BroadcastChannel){
   this.channel=new window.BroadcastChannel('e5-sip-incoming-'+sid);
   this.channel.onmessage=function(event){
    if(self.stopped)return;var value=event.data||{};
    if(value.type==='hello'){if(self.connected&&self.lastState)self.channel.postMessage({type:'state',state:self.lastState});return;}
    if(value.type==='expired'){self.expired=true;self.stop();return;}
    if(value.type==='gone'){if(!self.connected){self.reconnecting();self.following=false;self.retry(120);}return;}
    if(value.type==='state')self.paint(value.state);
    if((value.type==='state'||value.type==='beat')&&!self.connected){self.following=true;if(self.controller)self.controller.abort();self.retry(45000);}
   };
  }}catch(e){this.channel=null;}
  this.root=node('aside',null,'e5sip-incoming-root');this.root.setAttribute('aria-live','polite');
  var style=node('style');style.textContent=`
.e5sip-incoming-root{position:fixed;right:18px;bottom:18px;z-index:11000;width:min(360px,calc(100vw - 36px));display:grid;gap:10px;max-height:calc(100vh - 36px);overflow:auto;font-family:inherit}
.e5sip-incoming-card{box-sizing:border-box;display:grid;gap:10px;min-width:0;padding:16px;background:var(--surface,var(--background-color-high,var(--background-color,Canvas)));color:var(--text,CanvasText);border:1px solid var(--line,var(--border-color,#8b949e38));border-radius:var(--radius-base,14px);box-shadow:0 8px 36px #0003}
.e5sip-incoming-header{display:flex;align-items:center;justify-content:space-between;gap:8px;flex-wrap:wrap}
.e5sip-incoming-title{font-weight:650;font-size:13px;line-height:1.5}
.e5sip-incoming-slot{font-size:11px;line-height:1.5;opacity:.7}
.e5sip-incoming-identity{display:grid;gap:2px;min-width:0;text-align:center;overflow-wrap:anywhere}
.e5sip-incoming-name{font-size:18px;font-weight:650;line-height:1.4}
.e5sip-incoming-number{font-size:18px;font-weight:600;line-height:1.4}
.e5sip-incoming-name:not([hidden])+.e5sip-incoming-number{font-size:13px;font-weight:400;opacity:.75}
.e5sip-incoming-result{font-size:12px;line-height:1.5;opacity:.8;overflow-wrap:anywhere}
.e5sip-incoming-result:empty{display:none}
.e5sip-incoming-actions{display:flex;gap:10px;flex-wrap:wrap}
.e5sip-incoming-actions button{flex:1;min-width:100px;min-height:40px;border:1px solid var(--line,var(--border-color,#8b949e38));border-radius:var(--radius-base,9px);padding:7px 12px;font:inherit;font-size:13px;cursor:pointer;background:var(--surface,var(--background-color-high,var(--background-color,Canvas)));color:var(--text,CanvasText)}
.e5sip-incoming-actions button[data-action=answer]{background:var(--brand,var(--primary-color,#14897f));color:var(--primary-foreground,#fff);border-color:transparent}
.e5sip-incoming-actions button[data-action=reject]{color:var(--danger,#d34848)}
.e5sip-incoming-actions button:disabled{opacity:.5;cursor:default}
@media(max-width:480px){.e5sip-incoming-root{right:12px;bottom:12px;width:calc(100vw - 24px)}.e5sip-incoming-actions button{min-height:44px}}
`;
  document.head.appendChild(style);this.style=style;
  this.onhide=function(){self.stop();};window.addEventListener('pagehide',this.onhide,{once:true});
  if(!this.onshow){this.onshow=function(event){if(event.persisted&&self.stopped&&!self.expired){self.started=false;self.start();}};window.addEventListener('pageshow',this.onshow);}
  function begin(){if(self.stopped)return;document.body.appendChild(self.root);if(self.channel){self.channel.postMessage({type:'hello'});self.retry(120);}else self.listen();}
  if(document.body)begin();else document.addEventListener('DOMContentLoaded',begin,{once:true});
 },
 stop:function(){if(this.stopped)return;this.stopped=true;if(this.controller)this.controller.abort();if(this.timer)window.clearTimeout(this.timer);if(this.channel){if(this.connected)this.channel.postMessage({type:'gone'});this.channel.close();}if(this.root)this.root.remove();if(this.style)this.style.remove();},
 retry:function(delay){if(this.timer)window.clearTimeout(this.timer);var self=this;this.timer=window.setTimeout(function(){self.following=false;self.listen();},delay);},
 reconnecting:function(){this.cards.forEach(function(card){if(!card.busy)card.message.textContent=t('Reconnecting incoming notifications…');});},
 paint:function(state){
  if(!state||!Array.isArray(state.calls))return;
  var self=this,live=new Set();
  state.calls.filter(valid).forEach(function(call){
   var key=call.slot+':'+call.id;live.add(key);var card=self.cards.get(key);
   if(!card){
    var root=node('section',null,'e5sip-incoming-card');root.setAttribute('role','alertdialog');root.setAttribute('aria-label',t('Incoming call'));
    var title=node('div','Incoming call','e5sip-incoming-title'),name=node('div',null,'e5sip-incoming-name'),number=node('div',null,'e5sip-incoming-number'),slot=node('div',null,'e5sip-incoming-slot'),message=node('div',null,'e5sip-incoming-result');
    var header=node('div',null,'e5sip-incoming-header'),identity=node('div',null,'e5sip-incoming-identity');header.append(title,slot);identity.append(name,number);
    var actions=node('div',null,'e5sip-incoming-actions'),answer=node('button','Answer'),hangup=node('button','Hang up');answer.type=hangup.type='button';answer.dataset.action='answer';hangup.dataset.action='reject';actions.append(answer,hangup);root.append(header,identity,actions,message);self.root.appendChild(root);
    card={root:root,name:name,number:number,slot:slot,message:message,answer:answer,reject:hangup,busy:false,call:call};self.cards.set(key,card);
    answer.onclick=function(){self.handle(card,true);};hangup.onclick=function(){self.handle(card,false);};
   }
   card.call=call;card.name.textContent=typeof call.name==='string'?call.name:'';card.name.hidden=!card.name.textContent;card.number.textContent=call.number||t('Unknown caller');card.slot.textContent=t(call.slot===0?'Slot 0 (IMEI1)':'Slot 1 (IMEI2)');card.canAnswer=state.can_answer===true;card.canReject=state.can_reject===true;
   card.answer.disabled=card.busy||!card.canAnswer;card.reject.disabled=card.busy||!card.canReject;
   if(!card.busy)card.message.textContent=!card.canAnswer&&!card.canReject?t('Read-only access'):'';
  });
  this.cards.forEach(function(card,key){if(!live.has(key)){card.root.remove();self.cards.delete(key);}});
 },
 handle:async function(card,answer){
  if(this.stopped||card.busy||answer&&!card.canAnswer||!answer&&!card.canReject)return;
  card.busy=true;card.answer.disabled=card.reject.disabled=true;card.message.textContent=t(answer?'Opening web phone…':'Hanging up…');
  try{
   var call=card.call,value=checked(await(answer?prepare(call.id,call.slot):reject(call.id,call.slot)));
   if(this.stopped||!card.root.isConnected)return;
   if(answer){
    if(!/^[a-f0-9]{64}$/.test(value.ticket||''))throw Error('invalid_handoff');
    var target=new URL(L.url('admin/services/e5-sip/phone'),window.location.href);
    if(target.hostname!==window.location.hostname)throw Error('invalid_host');
    if(target.protocol!=='https:'){target.protocol='https:';target.port=/^[0-9]{1,5}$/.test(value.https_port||'')&&Number(value.https_port)>0&&Number(value.https_port)<=65535?value.https_port:'443';}
    target.hash='e5sip-answer='+value.ticket;window.location.assign(target.href);
   }else card.root.remove();
  }catch(e){if(!this.stopped&&card.root.isConnected)card.message.textContent=t('The call ended or could not be handled.');}
  finally{card.busy=false;if(!this.stopped){card.answer.disabled=!card.canAnswer;card.reject.disabled=!card.canReject;}}
 },
 listen:async function(){
  if(this.stopped)return;var self=this,generation=this.generation,controller=this.controller=new window.AbortController();
  try{
   var response=await window.fetch((L.env.cgi_base||'/cgi-bin')+'/e5-sip-notifications',{method:'GET',headers:{Authorization:'Bearer '+this.sid,Accept:'text/event-stream'},cache:'no-store',credentials:'same-origin',signal:controller.signal});
   if(response.status===401||response.status===403){this.expired=true;this.stop();return;}
   if(!response.ok||!response.body||!response.body.getReader)throw Error('stream_unavailable');
   var reader=response.body.getReader(),decoder=new TextDecoder(),buffer='';this.backoff=1000;this.connected=true;
   for(;;){
    var next=await reader.read();if(next.done||this.stopped||generation!==this.generation)break;
    buffer+=decoder.decode(next.value,{stream:true});if(buffer.length>65536)throw Error('stream_too_large');
    var boundary;
    while((boundary=buffer.indexOf('\n\n'))>=0){
     var block=buffer.slice(0,boundary);buffer=buffer.slice(boundary+2);var event='',data='';block.split('\n').forEach(function(line){if(line.startsWith('event: '))event=line.slice(7);else if(line.startsWith('data: '))data+=line.slice(6);});
     if(event==='expired'){this.expired=true;if(this.channel)this.channel.postMessage({type:'expired'});this.stop();return;}
     if(event==='incoming'){var state=JSON.parse(data);this.lastState=state;this.paint(state);if(this.channel)this.channel.postMessage({type:'state',state:state});}
     else if(event==='keepalive'&&this.channel)this.channel.postMessage({type:'beat'});
    }
   }
  }catch(e){}finally{controller.abort();if(generation===this.generation){if(!this.stopped)this.reconnecting();if(this.connected&&this.channel&&!this.stopped)this.channel.postMessage({type:'gone'});this.connected=false;}}
  if(generation===this.generation&&!this.stopped&&!this.following){this.retry(this.backoff);this.backoff=Math.min(this.backoff*2,30000);}
 }
});
