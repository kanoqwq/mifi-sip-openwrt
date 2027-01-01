'use strict';
'require view';
'require rpc';
'require ui';
'require dom';
'require e5-sip.ui as sipui';
'require e5-sip.media as mediaui';

var api={};var schema={mailbox_list:['search','offset'],mailbox_save:['settings'],mailbox_edit:['id','title','note','read'],mailbox_delete:['id'],mailbox_audio:['id','offset'],greeting_start:['slot'],greeting_chunk:['id','offset','data','final'],greeting_cancel:['id'],greeting_delete:['slot'],greeting_audio:['slot','offset','original']};
Object.keys(schema).forEach(function(name){api[name]=rpc.declare({object:'e5-sip',method:name,params:schema[name]});});
var reasons={invalid_greeting_mix:_('Greeting mix volume must be a whole number from 0 to 100 percent.'),invalid_mailbox_whitelist:_('Use up to 64 number patterns, one per line. Only digits, a leading +, * and ? are supported.'),invalid_request:_('Invalid request. Refresh the page and try again.'),gateway_not_running:_('Start the gateway from Overview before managing voicemail.'),invalid_greeting_delay:_('Greeting delay must be a whole number from 0 to 10000 milliseconds.'),invalid_mailbox_settings:_('Answer delay must leave at least five seconds before the ring budget. Check all duration fields.'),mailbox_quota_exceeded:_('Voicemail storage quota is full. Download and remove old messages first.'),mailbox_storage_full:_('Not enough free storage. No call will be answered.'),recording_busy:_('A message is being recorded. Try again after the call ends.'),invalid_voicemail_wav:_('Use a PCM WAV or convert the audio again.'),voicemail_requires_downlink_capture:_('Voicemail requires an isolated downlink capture profile.'),upload_not_found:_('The upload expired. Select the file and upload again.'),invalid_upload_chunk:_('Upload position did not match. Start a new upload.')};
function checked(result){if(!result||result.error)throw new Error(reasons[result&&result.error]||result&&result.error||_('Gateway did not answer.'));return result;}
var button=sipui.button;
var field=sipui.field;
var maxMailboxBytes=64*1024*1024,maxGreetingSourceBytes=10*1024*1024,greetingRate=16000;
function slotLabel(slot){return slot===0?_('Slot 0 (IMEI1)'):slot===1?_('Slot 1 (IMEI2)'):_('Unknown slot');}
var activeDialog=null;
function hide(){activeDialog=null;ui.hideModal();}
function modal(title,content){activeDialog={title:title,content:content};sipui.modal(title,[E('div',{class:'e5sip-dialog'},content)]);}
function pcmWave(samples){var buffer=new ArrayBuffer(44+samples.length*2),d=new DataView(buffer);function word(offset,s){for(var i=0;i<s.length;i++)d.setUint8(offset+i,s.charCodeAt(i));}word(0,'RIFF');d.setUint32(4,36+samples.length*2,true);word(8,'WAVEfmt ');d.setUint32(16,16,true);d.setUint16(20,1,true);d.setUint16(22,1,true);d.setUint32(24,greetingRate,true);d.setUint32(28,greetingRate*2,true);d.setUint16(32,2,true);d.setUint16(34,16,true);word(36,'data');d.setUint32(40,samples.length*2,true);for(var i=0;i<samples.length;i++){var v=Math.max(-1,Math.min(1,samples[i]));d.setInt16(44+i*2,v<0?v*32768:v*32767,true);}return new Uint8Array(buffer);}
function telephoneCopy(audio,Offline){
 function render(buffer,rate,filter){
  var offline=new Offline(1,Math.ceil(buffer.duration*rate),rate),source=offline.createBufferSource(),tail=source;source.buffer=buffer;
  // Filter at the source rate BEFORE reducing to 16 kHz: browsers may use
  // interpolation alone, folding high frequencies into the voice band.
  if(filter)for(var k=0;k<4;k++){var low=offline.createBiquadFilter();low.type='lowpass';low.frequency.value=6800;low.Q.value=1/(2*Math.cos((2*k+1)*Math.PI/16));tail.connect(low);tail=low;}
  tail.connect(offline.destination);source.start();return offline.startRendering();
 }
 var prepared=audio.sampleRate>greetingRate?render(audio,audio.sampleRate,true):Promise.resolve(audio);
 return prepared.then(function(filtered){return render(filtered,greetingRate,false);});
}
function convert(file){
	if(!file||file.size<1||file.size>maxGreetingSourceBytes)return Promise.reject(new Error(_('Choose a nonempty audio file smaller than 10 MiB.')));
 var Audio=window.AudioContext||window.webkitAudioContext,Offline=window.OfflineAudioContext||window.webkitOfflineAudioContext;
 if(!Audio||!Offline)return Promise.reject(new Error(_('This browser cannot convert audio. Use a recent browser.')));
 var original,mime=(file.type||'application/octet-stream').split(';')[0].trim().toLowerCase();if(!/^audio\/[a-z0-9][a-z0-9.+-]{0,63}$/.test(mime))mime='application/octet-stream';
 var context=new Audio();return file.arrayBuffer().then(function(data){original=new Uint8Array(data);return context.decodeAudioData(data.slice(0));}).then(function(audio){
	if(!isFinite(audio.duration)||audio.duration<=0)throw new Error(_('The greeting must be longer than zero seconds.'));
	if(44+Math.ceil(audio.duration*greetingRate)*2+original.byteLength+65536>maxMailboxBytes)throw new Error(_('The prepared greeting exceeds the mailbox storage quota.'));
  return telephoneCopy(audio,Offline);
	}).then(function(audio){var wave=pcmWave(audio.getChannelData(0));if(wave.byteLength+original.byteLength+65536>maxMailboxBytes)throw new Error(_('The prepared greeting exceeds the mailbox storage quota.'));return mediaui.packGreeting(wave,original,mime);}).then(function(bundle){if(bundle.byteLength>maxMailboxBytes)throw new Error(_('The prepared greeting exceeds the mailbox storage quota.'));return bundle;}).finally(function(){return context.close();});
}
function states(state){return {saved:_('Saved'),interrupted:_('Interrupted recording'),error:_('Recording error'),recording:_('Recording…')}[state]||state;}

return view.extend({
 handleSave:null,handleSaveApply:null,handleReset:null,
 notify:function(message,error){this.feedback.hidden=false;this.feedback.classList.toggle('warn',!!error);dom.content(this.feedback,[E('span',{},message),button(_('Close'),L.bind(function(){this.feedback.hidden=true;},this))]);},
 busy:function(title,operation,restore){var self=this,previous=activeDialog;if(this.working)return Promise.reject(new Error(_('An operation is already in progress.')));this.working=true;this.progress=E('p',{},_('Please wait…'));modal(title,[E('div',{class:'e5sip-progress'},[E('span',{class:'spinning'}),this.progress])]);return Promise.resolve().then(operation).then(function(value){self.working=false;hide();if(restore&&previous)modal(previous.title,previous.content);return value;}).catch(function(err){self.working=false;hide();if(previous)modal(previous.title,previous.content);self.notify(err.message,true);throw err;});},
 refresh:function(){var self=this,generation=this.refreshId=(this.refreshId||0)+1;dom.content(this.listStatus,_('Loading messages…'));return api.mailbox_list(this.query.value.trim(),this.offset).then(checked).then(function(result){if(generation!==self.refreshId)return;self.result=result;self.offset=result.offset;if(!self.dirty)self.fillSettings(result.settings);self.drawMessages(result);dom.content(self.readiness,result.ready?_('Voicemail audio is ready.'):_('Automatic answering is unavailable:')+' '+(reasons[result.reason]||result.reason||_('Audio is not ready.')));self.readiness.classList.toggle('warn',!result.ready);}).catch(function(error){if(generation!==self.refreshId)return;dom.content(self.listStatus,_('Messages could not be loaded.'));dom.content(self.readiness,_('Voicemail service is unavailable.'));self.readiness.classList.toggle('warn',true);self.notify(error.message,true);});},
 fillSettings:function(settings){var self=this;this.fields.forEach(function(f,slot){var v=settings.slots[slot];f.enabled.checked=v.enabled;f.delay.value=String(v.delay);f.budget.value=String(v.ring_budget);f.max.value=String(v.max_seconds);f.greetingDelay.value=String(v.greeting_delay_ms==null?500:v.greeting_delay_ms);f.greetingMix.value=String(v.greeting_mix_percent==null?5:v.greeting_mix_percent);dom.content(f.mixValue,f.greetingMix.value+'%');f.whitelist.value=(v.whitelist||[]).join('\n');});},
 saveSettings:function(){
  var self=this,slots=this.fields.map(function(f){return {enabled:f.enabled.checked,delay:Number(f.delay.value),ring_budget:Number(f.budget.value),max_seconds:Number(f.max.value),greeting_delay_ms:f.greetingDelay.value.trim()===''?NaN:Number(f.greetingDelay.value),greeting_mix_percent:Number(f.greetingMix.value),whitelist:f.whitelist.value.split(/[\n,]+/).map(function(n){return n.trim();}).filter(Boolean)};});
  if(slots.some(function(v){return !Number.isInteger(v.greeting_mix_percent)||v.greeting_mix_percent<0||v.greeting_mix_percent>100;})){this.notify(reasons.invalid_greeting_mix,true);return;}
  if(slots.some(function(v){return v.whitelist.length>64||v.whitelist.some(function(p){return !/^\+?[0-9*?]{1,63}$/.test(p);});})){this.notify(reasons.invalid_mailbox_whitelist,true);return;}
  if(slots.some(function(v){return !Number.isInteger(v.greeting_delay_ms)||v.greeting_delay_ms<0||v.greeting_delay_ms>10000;})){this.notify(reasons.invalid_greeting_delay,true);return;}
  if(slots.some(function(v){return !Number.isInteger(v.delay)||!Number.isInteger(v.ring_budget)||!Number.isInteger(v.max_seconds)||v.ring_budget<10||v.ring_budget>60||v.delay<1||v.delay>v.ring_budget-5||v.max_seconds<5||v.max_seconds>600;})){this.notify(reasons.invalid_mailbox_settings,true);return;}
  function save(){self.busy(_('Saving voicemail settings…'),function(){return api.mailbox_save(JSON.stringify({slots:slots})).then(checked);}).then(function(){self.dirty=false;self.notify(_('Voicemail settings saved.'));return self.refresh();}).catch(function(){});}
  if(slots.some(function(v,slot){return v.enabled&&!(self.result&&self.result.settings.slots[slot].enabled);})){modal(_('Enable automatic answering?'),[E('p',{},_('Voicemail will answer incoming cellular calls after the configured delay, even when no browser or Linphone is open. Carrier call charges may apply.')),E('div',{class:'e5sip-dialog-footer'},[button(_('Cancel'),hide),button(_('Enable and save'),save,true)])]);}else save();
 },
 uploadGreeting:function(slot,file){
  var self=this,id='';this.busy(_('Preparing greeting…'),function(){return convert(file).then(function(wave){return api.greeting_start(slot).then(checked).then(function(start){id=start.id;var offset=0;function next(){var part=wave.subarray(offset,offset+16384),data=window.btoa(String.fromCharCode.apply(null,part)),final=offset+part.length===wave.length;return api.greeting_chunk(id,offset,data,final).then(checked).then(function(result){if(result.offset!==offset+part.length)throw new Error(_('Upload verification failed.'));offset=result.offset;dom.content(self.progress,_('Uploading greeting…')+' '+Math.floor(offset*100/wave.length)+'%');if(!final)return next();id='';});}return next();});});
  }).then(function(){self.notify(_('Greeting saved. Preview uses the original file.'));}).catch(function(){if(id)api.greeting_cancel(id).catch(function(){});});
 },
 fetchAudio:function(method,identity){var data=[],offset=0,total=null,mime=null;function next(){var request=method==='greeting_audio'?api[method](identity,offset,true):api[method](identity,offset);return request.then(checked).then(function(result){
  var type=result.mime||'audio/wav',maximum=method==='greeting_audio'?10*1024*1024:9600044,minimum=method==='greeting_audio'?1:44;
  if(result.offset!==offset||!Number.isInteger(result.total)||result.total<minimum||result.total>maximum||result.data.length>32768||(total!==null&&total!==result.total)||(mime!==null&&mime!==type)||!(/^(audio\/[a-z0-9][a-z0-9.+-]{0,63}|application\/octet-stream)$/.test(type)))throw new Error(_('Audio changed during download. Try again.'));
  total=result.total;mime=type;var decoded=window.atob(result.data),chunk=new Uint8Array(decoded.length);for(var i=0;i<chunk.length;i++)chunk[i]=decoded.charCodeAt(i);if(!chunk.length&&offset<total)throw new Error(_('Incomplete audio download.'));data.push(chunk);offset+=chunk.length;if(offset>total)throw new Error(_('Invalid audio response.'));if(offset<total)return next();return new Blob(data,{type:mime});});}return next();},
 play:function(method,identity,player){var self=this;this.busy(_('Loading audio…'),function(){return self.fetchAudio(method,identity);},true).then(function(blob){if(player.dataset.audioUrl){window.URL.revokeObjectURL(player.dataset.audioUrl);self.urls=self.urls.filter(function(u){return u!==player.dataset.audioUrl;});}var url=window.URL.createObjectURL(blob);self.urls.push(url);player.dataset.audioUrl=url;player.src=url;player.hidden=false;if(self.players.indexOf(player)<0)self.players.push(player);return mediaui.enhance(player,blob).then(function(){return player.play();});}).catch(function(err){if(err&&err.name==='NotAllowedError')self.notify(_('Tap the audio player to allow call playback.'),false);});},
 download:function(entry){var self=this;this.busy(_('Preparing download…'),function(){return self.fetchAudio('mailbox_audio',entry.id);},true).then(function(blob){var url=window.URL.createObjectURL(blob),link=E('a',{href:url,download:'voicemail-slot-'+entry.slot+'-'+entry.id+'.wav'});document.body.appendChild(link);link.click();link.remove();window.setTimeout(function(){window.URL.revokeObjectURL(url);},10000);}).catch(function(){});},
 showEntry:function(entry){
  var self=this,title=E('input',{type:'text',value:entry.title||'',maxlength:80}),note=E('textarea',{rows:4,maxlength:1000},entry.note||''),read=E('input',{type:'checkbox'});read.checked=true;
  var audio=E('audio',{controls:true,hidden:true,'aria-label':_('Voicemail playback')}),play=button(_('Play'),function(){self.play('mailbox_audio',entry.id,audio);},false,{disabled:entry.state==='recording'||entry.seconds<=0});
  function close(){mediaui.dispose(audio);if(audio.dataset.audioUrl){window.URL.revokeObjectURL(audio.dataset.audioUrl);self.urls=self.urls.filter(function(u){return u!==audio.dataset.audioUrl;});}hide();}
  modal(_('Voicemail message'),[E('p',{},slotLabel(entry.slot)+' · '+(entry.number||_('Anonymous'))+' · '+new Date(entry.created).toLocaleString()),E('p',{},states(entry.state)+' · '+Math.round(entry.seconds)+' '+_('sec')),entry.error?E('p',{class:'e5sip-notice warn'},_('Recording did not complete normally. Saved audio is retained.')):'',E('div',{class:'e5sip-fields'},[field(_('Title'),title),field(_('Read'),read)]),field(_('Notes'),note),audio,E('div',{class:'e5sip-actions'},[play,button(_('Download'),function(){self.download(entry);},false,{disabled:entry.state==='recording'||entry.seconds<=0})]),E('div',{class:'e5sip-dialog-footer'},[button(_('Close'),close),button(_('Save'),function(){self.busy(_('Saving message…'),function(){return api.mailbox_edit(entry.id,title.value,note.value,read.checked).then(checked);}).then(function(){self.notify(_('Message saved.'));self.refresh();}).catch(function(){});},true)])]);
  if(!entry.read)api.mailbox_edit(entry.id,entry.title||'',entry.note||'',true).then(checked).then(function(){entry.read=true;self.refresh();}).catch(function(e){self.notify(e.message,true);});
 },
 removeEntry:function(entry){var self=this;modal(_('Delete voicemail'),[E('p',{},_('Delete this recording and its notes? Download a copy first if you want to keep it.')),E('strong',{},entry.title||entry.number||slotLabel(entry.slot)),E('div',{class:'e5sip-dialog-footer'},[button(_('Cancel'),hide),button(_('Delete'),function(){self.busy(_('Deleting message…'),function(){return api.mailbox_delete(entry.id).then(checked);}).then(function(){self.refresh();}).catch(function(){});},true)])]);},
 drawMessages:function(result){
  var self=this;dom.content(this.listStatus,String(result.total)+' '+_('messages'));
  dom.content(this.messages,result.messages.length?result.messages.map(function(entry){
   var remove=button(_('Delete'),function(){self.removeEntry(entry);},false,{disabled:entry.state==='recording'});remove.classList.toggle('e5sip-danger',true);
   return E('article',{class:'e5sip-message'},[
    E('div',{class:'e5sip-message-body'},[
     E('div',{class:'e5sip-account-title'},[E('strong',{},entry.title||entry.number||_('Anonymous')),E('span',{class:'e5sip-badge '+(!entry.read?'good':'')},entry.read?_('Read'):_('Unread'))]),
     E('div',{class:'e5sip-message-meta'},[E('span',{},slotLabel(entry.slot)),E('time',{},new Date(entry.created).toLocaleString()),E('span',{},states(entry.state)+' · '+Math.round(entry.seconds)+' '+_('sec'))]),
     entry.note?E('p',{class:'e5sip-record-note'},entry.note):''
    ]),
    E('div',{class:'e5sip-row-actions'},[button(_('Open'),function(){self.showEntry(entry);},true),button(_('Download'),function(){self.download(entry);},false,{disabled:entry.state==='recording'||entry.seconds<=0}),remove])
   ]);
  }):[E('div',{class:'e5sip-empty'},[E('strong',{},_('No voicemail messages.')),E('p',{},_('New recordings will appear here after automatic answering is enabled.'))])]);
  this.previous.disabled=result.offset===0;this.next.disabled=result.offset+result.messages.length>=result.total;
 },
 selectSlot:function(slot){
  this.selectedSlot=slot;
  this.slotCards.forEach(function(card,index){card.hidden=index!==slot;});
  this.slotTabs.forEach(function(tab,index){tab.classList.toggle('active',index===slot);tab.setAttribute('aria-selected',String(index===slot));tab.setAttribute('tabindex',index===slot?'0':'-1');});
 },
 render:function(){
  var self=this;this.urls=[];this.players=[];this.offset=0;this.dirty=false;this.feedback=E('div',{class:'e5sip-notice',hidden:true,role:'status'});this.readiness=E('div',{class:'e5sip-notice',role:'status'},_('Checking voicemail audio…'));this.fields=[];
  var cards=[0,1].map(function(slot){var f={enabled:E('input',{type:'checkbox'}),delay:E('input',{type:'number',min:1,max:55,value:10}),budget:E('input',{type:'number',min:10,max:60,value:30}),max:E('input',{type:'number',min:5,max:600,value:120}),greetingDelay:E('input',{type:'number',min:0,max:10000,step:1,value:500}),greetingMix:E('input',{type:'range',min:0,max:100,step:1,value:5,'aria-label':_('Greeting volume in recordings')}),mixValue:E('output',{},'5%'),whitelist:E('textarea',{rows:3,maxlength:4160,placeholder:'138*\n*1234*'})};self.fields.push(f);Object.keys(f).forEach(function(k){f[k].addEventListener('input',function(){self.dirty=true;});f[k].addEventListener('change',function(){self.dirty=true;});});
   f.greetingMix.addEventListener('input',function(){dom.content(f.mixValue,f.greetingMix.value+'%');});
   var file=E('input',{type:'file',accept:'audio/*','aria-label':_('Greeting audio')}),audio=E('audio',{controls:true,hidden:true,'aria-label':_('Greeting playback')});file.addEventListener('change',function(){if(file.files&&file.files[0])self.uploadGreeting(slot,file.files[0]);});
   f.enabled.setAttribute('role','switch');f.enabled.setAttribute('aria-label',slotLabel(slot)+' · '+_('Automatically answer'));
   file.hidden=true;
   return E('section',{class:'e5sip-panel e5sip-mailbox-slot'},[
    E('div',{class:'e5sip-slot-header'},[E('h3',{},slotLabel(slot)),E('label',{class:'e5sip-toggle'},[f.enabled,E('span',{class:'e5sip-switch','aria-hidden':'true'}),E('span',{},_('Automatically answer'))])]),
    E('div',{class:'e5sip-fields'},[field(_('Answer after (seconds)'),f.delay),field(_('Maximum recording (seconds)'),f.max)]),
    E('details',{class:'e5sip-timing'},[E('summary',{},_('Ring timing')),field(_('Ring budget (seconds)'),f.budget,_('The carrier may end ringing earlier. The call is checked again before answering.'))]),
    E('div',{class:'e5sip-greeting'},[
     E('h4',{},_('Greeting')),E('p',{class:'e5sip-muted'},_('Upload audio longer than zero seconds. The original file is limited to 10 MiB; the telephone copy uses the available mailbox storage. Without a custom greeting, a short beep is played.')),
     field(_('Greeting volume in recordings'),E('div',{class:'e5sip-mix-volume'},[f.greetingMix,f.mixValue])),E('p',{class:'e5sip-muted'},_('Only changes the greeting mixed into saved messages. Default: 5%; 0% records only the caller. The caller hears the original greeting.')),
     field(_('Voicemail whitelist'),f.whitelist),E('p',{class:'e5sip-muted'},_('Matching callers ring normally and are never answered by voicemail. One pattern per line: 138* starts with 138, *1234* contains 1234, and ? matches one digit. Use + or international prefixes exactly as shown by caller ID.')),
     field(_('Delay after answering (ms)'),f.greetingDelay),E('p',{class:'e5sip-muted'},_('Wait after answering before playing the greeting. Default: 500 ms; range: 0–10000 ms.')),
     file,E('div',{class:'e5sip-actions'},[
      button(_('Upload greeting'),function(){file.click();},true),
      button(_('Listen to greeting'),function(){self.play('greeting_audio',slot,audio);}),
      button(_('Restore default beep'),function(){modal(_('Restore greeting?'),[E('p',{},_('Remove this slot custom greeting and use the default beep?')),E('div',{class:'e5sip-dialog-footer'},[button(_('Cancel'),hide),button(_('Restore'),function(){self.busy(_('Restoring greeting…'),function(){return api.greeting_delete(slot).then(checked);}).then(function(){self.notify(_('Default greeting restored.'));}).catch(function(){});},true)])]);})
     ]),audio
    ])
   ]);

  });
  this.slotCards=cards;this.slotTabs=[0,1].map(function(slot){
   var tab=button(slotLabel(slot),function(){self.selectSlot(slot);},false,{role:'tab',id:'e5sip-mailbox-tab-'+slot,'aria-controls':'e5sip-mailbox-slot-'+slot});
   cards[slot].id='e5sip-mailbox-slot-'+slot;cards[slot].setAttribute('role','tabpanel');cards[slot].setAttribute('aria-labelledby','e5sip-mailbox-tab-'+slot);
   tab.addEventListener('keydown',function(event){var target=event.key==='ArrowRight'?1:event.key==='ArrowLeft'?0:null;if(target!==null){event.preventDefault();self.selectSlot(target);self.slotTabs[target].focus();}});
   return tab;
  });this.selectSlot(0);
  this.query=E('input',{type:'search',placeholder:_('Search caller, title or notes'),'aria-label':_('Search voicemail')});this.listStatus=E('span',{class:'e5sip-muted',role:'status'},_('Loading messages…'));this.messages=E('div',{class:'e5sip-message-list',tabindex:0,role:'region','aria-label':_('Messages')});
  this.previous=button(_('Previous'),function(){self.offset=Math.max(0,self.offset-25);self.refresh();});this.next=button(_('Next'),function(){self.offset+=25;self.refresh();});
  var root=E('div',{class:'e5sip e5sip-mailbox'},[
   sipui.stylesheet(),
   sipui.header(_('Voicemail'),_('Answer unattended calls and keep private recordings.')),this.feedback,
   E('div',{class:'e5sip-mailbox-layout'},[
   E('section',{class:'e5sip-panel e5sip-inbox'},[
    E('div',{class:'e5sip-heading'},[E('h3',{},_('Messages')),this.listStatus]),
    E('div',{class:'e5sip-toolbar'},[this.query,button(_('Search'),function(){self.offset=0;self.refresh();}),button(_('Refresh'),function(){self.refresh();})]),
    this.messages,E('div',{class:'e5sip-pagination'},[this.previous,this.next])
   ]),
   E('section',{class:'e5sip-mailbox-settings'},[
    E('div',{class:'e5sip-heading e5sip-settings-heading'},[E('div',{},[E('h3',{},_('Automatic answering')),E('p',{class:'e5sip-muted'},_('Settings are saved separately for each slot.'))]),button(_('Save voicemail settings'),function(){self.saveSettings();},true)]),
    this.readiness,E('div',{class:'e5sip-slot-tabs',role:'tablist','aria-label':_('Slot')},this.slotTabs),E('div',{class:'e5sip-slot-content'},cards)
   ])
   ])
  ]);
  this.query.addEventListener('keydown',function(event){if(event.key==='Enter'){self.offset=0;self.refresh();}});window.addEventListener('pagehide',function(){self.players.forEach(function(p){mediaui.dispose(p);});self.urls.forEach(function(url){window.URL.revokeObjectURL(url);});},{once:true});this.refresh();return root;
 }
});
