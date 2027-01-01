'use strict';
'require view';
'require rpc';
'require ui';
'require dom';
'require e5-sip.ui as sipui';
'require e5-sip.media as mediaui';

var offerRPC=rpc.declare({object:'e5-sip',method:'web_offer',params:['sdp','slot']}),closeRPC=rpc.declare({object:'e5-sip',method:'web_close',params:['id']});
var incomingTake=rpc.declare({object:'e5-sip',method:'incoming_take',params:['id'],nobatch:true});
var contactLookup=rpc.declare({object:'e5-sip',method:'contacts_lookup',params:['number']});
function checked(r){if(!r||r.error)throw new Error(reasons[r&&r.error]||r&&r.error||_('Gateway did not answer.'));return r;}
var button=sipui.button;
function icon(name){return E('span',{class:'e5sip-phone-icon e5sip-icon-'+name,'aria-hidden':'true'});}
function slotLabel(slot){return slot===0 ? _('Slot 0 (IMEI1)') : _('Slot 1 (IMEI2)');}
function gather(pc){return new Promise(function(resolve,reject){var timer;function done(){pc.removeEventListener('icegatheringstatechange',changed);window.clearTimeout(timer);}function changed(){if(pc.iceGatheringState==='complete'){done();resolve();}}timer=window.setTimeout(function(){done();reject(new Error(_('Media connection preparation timed out.')));},12000);pc.addEventListener('icegatheringstatechange',changed);changed();});}
var reasons={dtmf_failed:_('The modem rejected the touch tone. Please try again during the connected call.'),recording_unavailable:_('Call recording is unavailable.'),recording_busy:_('A recording is already in progress.'),recording_finishing:_('The recording is being saved.'),mailbox_quota_exceeded:_('Recording storage is full. Download and remove old recordings first.'),mailbox_storage_full:_('Not enough storage to start recording.'),invalid_request:_('Invalid request. Refresh the page and try again.'),service_unavailable:_('The gateway service is unavailable.'),gateway_not_running:_('Start the gateway from Overview first.'),webphone_busy:_('Too many web clients are connected.'),pcmu_audio_required:_('This browser does not support PCMU audio.'),webphone_not_connected:_('Connect the microphone and media first.'),call_busy:_('Another call is already in progress.'),call_not_owned:_('This call belongs to another client.'),call_no_longer_ringing:_('The call is no longer ringing.'),webphone_slot_not_ready:_('The selected slot is not ready for calls.'),slot_changed_reconnect_required:_('Disconnect before changing the slot.'),media_start_failed:_('Call audio could not start.'),cellular_call_failed:_('The cellular call could not be started.'),media_unavailable:_('Call audio is unavailable.'),pcm_backend_unavailable:_('The installed audio backend does not support web calls.')};

return view.extend({
 handleSave:null,handleSaveApply:null,handleReset:null,
 consumeIncoming:function(){
  var match=/^#e5sip-answer=([a-f0-9]{64})$/.exec(window.location.hash||'');
  if(!match||this.phoneDisposed)return;
  var self=this;
  if(window.location.protocol!=='https:'){var target=new URL(window.location.href);target.protocol='https:';target.port='';window.location.assign(target.href);return;}
  if(window.history&&window.history.replaceState)window.history.replaceState(null,'',window.location.pathname+window.location.search);
  return incomingTake(match[1]).then(checked).then(function(value){
   if(self.phoneDisposed)return;
   if(typeof value.id!=='string'||!value.id||(value.slot!==0&&value.slot!==1))throw Error('invalid_handoff');
   var current=self.state&&self.state.call;if(current&&(current.active||current.local||!current.incoming||current.slot!==value.slot))throw Error('call_busy');
   if(self.attempt&&self.attempt.slot!==value.slot)self.cleanup(self.attempt);
   self.incomingHandoff={id:value.id,slot:value.slot};
   self.slot.value=String(value.slot);
   self.incomingNotice=self.notice(_('Connecting microphone to answer the incoming call…'),false);
   if(!self.attempt)return self.connect();
   self.maybeAnswerIncoming();
  }).catch(function(){if(!self.phoneDisposed)self.notice(_('The incoming call ended or the answer link expired.'),true);});
 },
 maybeAnswerIncoming:function(){
  var pending=this.incomingHandoff,a=this.attempt;
  if(!pending||!a||!a.ready||!a.mediaReady||a.closed||!this.state||!this.state.ready)return;
  var call=(this.state.calls||[]).find(function(c){return c.id===pending.id&&c.card===pending.slot&&c.direction==='incoming'&&(c.state==='ringing-in'||c.state==='waiting');});
  this.incomingHandoff=null;
  this.clearIncomingNotice();
  var current=this.state.call;
  if(!call||a.slot!==pending.slot||current&&(current.active||current.local||!current.incoming||current.slot!==pending.slot)){this.notice(_('The incoming call ended or the answer link expired.'),true);return;}
  this.command('answer',{id:pending.id}).catch(function(){});
 },
 load:function(){return mediaui.adapter().catch(function(){if(!window.RTCPeerConnection)throw new Error(_('This browser does not support secure WebRTC audio.'));});},
 notice:function(message,error){var token=this.noticeToken={};this.feedback.hidden=false;this.feedback.classList.toggle('warn',!!error);dom.content(this.feedback,[E('span',{},message),button(_('Close'),L.bind(function(){this.feedback.hidden=true;},this))]);return token;},
 clearIncomingNotice:function(){var token=this.incomingNotice;this.incomingNotice=null;if(token&&this.noticeToken===token){this.feedback.hidden=true;dom.content(this.feedback,[]);this.noticeToken=null;}},
 cleanup:function(a){
  if(!a||a.closed)return;a.closed=true;
  if(a.levels)a.levels.close();
  if(a.session)closeRPC(a.session).catch(function(){});
  if(a.dc){a.dc.onclose=null;try{a.dc.close();}catch(e){}}
  if(a.pc){a.pc.onconnectionstatechange=null;try{a.pc.close();}catch(e){}}
  if(a.stream)a.stream.getTracks().forEach(function(t){t.stop();});
  if(this.sounds)this.sounds.stopRingback();
  Object.keys(a.pending||{}).forEach(function(key){window.clearTimeout(a.pending[key].timer);a.pending[key].reject(new Error(_('Web phone disconnected.')));});a.pending={};
  if(this.attempt===a){this.incomingHandoff=null;this.clearIncomingNotice();this.attempt=null;this.state=null;this.remote.srcObject=null;this.paintLevel('input',{available:false,level:0});this.paintLevel('output',{available:false,level:0});this.updatePhone();}
 },
 httpsPrompt:function(){
  var self=this,target=new URL(window.location.href);target.protocol='https:';if(target.port!=='443')target.port='';
  var url=E('input',{type:'url',value:target.href,'aria-label':_('HTTPS address')});
  ui.showModal(_('HTTPS is required'),[E('div',{class:'e5sip-dialog'},[E('p',{},_('Microphone access requires HTTPS. Open this device over HTTPS and accept its certificate before connecting. You can adjust the HTTPS port below.')),url,E('div',{class:'e5sip-dialog-footer'},[button(_('Cancel'),ui.hideModal),button(_('Open HTTPS'),function(){try{var next=new URL(url.value);if(next.protocol!=='https:'||next.hostname!==window.location.hostname||next.username||next.password)throw new Error(_('Use this device HTTPS address.'));window.location.assign(next.href);}catch(e){self.notice(e.message,true);}},true)])])],'e5sip-modal');
 },
 connect:function(){
  var self=this;
  if(window.location.protocol!=='https:'||!window.isSecureContext){this.httpsPrompt();return Promise.resolve();}
  if(!window.RTCPeerConnection||!window.navigator.mediaDevices||!window.navigator.mediaDevices.getUserMedia){this.notice(_('This browser does not support secure WebRTC audio.'),true);return Promise.resolve();}
  if(this.attempt)return Promise.resolve();
  var a={pending:{},seq:0,slot:Number(this.slot.value),closed:false,owner:'',session:'',ready:false};this.attempt=a;this.updatePhone();
  a.levels=mediaui.levels(function(key,value){self.paintLevel(key,value);});
  ui.showModal(_('Preparing web phone…'),[E('div',{class:'e5sip-progress'},[E('span',{class:'spinning'}),E('p',{},_('Allow microphone access, then wait for the encrypted media connection.'))]),button(_('Cancel'),function(){self.cleanup(a);ui.hideModal();})],'e5sip-modal');
  function current(){if(a.closed||self.attempt!==a)throw new Error(_('Web phone disconnected.'));}
  return window.navigator.mediaDevices.getUserMedia({audio:{echoCancellation:true,noiseSuppression:true,autoGainControl:true},video:false}).then(function(stream){
   a.stream=stream;if(a.closed){stream.getTracks().forEach(function(t){t.stop();});current();}current();
   self.sounds.prime();
   var pc=a.pc=new window.RTCPeerConnection({iceServers:[],bundlePolicy:'max-bundle'});
   stream.getAudioTracks().forEach(function(track){track.enabled=self.microphoneEnabled;pc.addTrack(track,stream);});
   a.levels.attach('input',stream);self.syncAudio();
   if(window.RTCRtpSender&&window.RTCRtpSender.getCapabilities){var codecs=window.RTCRtpSender.getCapabilities('audio').codecs.filter(function(c){var mime=c.mimeType.toLowerCase();return (mime==='audio/pcmu'&&c.clockRate===8000)||(mime==='audio/opus'&&c.clockRate===48000);});if(!codecs.length)throw new Error(_('This browser does not support PCMU audio.'));pc.getTransceivers().forEach(function(t){if(t.setCodecPreferences)t.setCodecPreferences(codecs);});}
   pc.ontrack=function(event){if(a.closed)return;var stream=event.streams[0]||new window.MediaStream([event.track]);self.remote.srcObject=stream;a.levels.attach('output',stream);self.syncAudio();self.remote.play().catch(function(){self.notice(_('Tap the audio player to allow call playback.'),false);});};
   pc.onconnectionstatechange=function(){if(a.closed)return;if(pc.connectionState==='failed'||pc.connectionState==='closed'){self.cleanup(a);self.notice(_('Media connection ended. Reconnect before making another call.'),true);}else self.updatePhone();};
   var dc=a.dc=pc.createDataChannel('e5sip-control',{ordered:true});
   dc.onopen=function(){if(a.closed)return;a.ready=true;self.updatePhone();};
   dc.onclose=function(){if(!a.closed){self.cleanup(a);ui.hideModal();self.notice(_('Web phone disconnected.'),true);}};
   dc.onmessage=function(event){if(a.closed)return;try{var message=JSON.parse(event.data);if(message.type==='result'){var request=a.pending[message.seq];if(request){delete a.pending[message.seq];window.clearTimeout(request.timer);if(message.error)request.reject(new Error(reasons[message.error]||message.error));else request.resolve(message);}}
    else if(message.type==='recording'){self.recording=message.state;self.updatePhone();}
    else if(message.type==='media'){a.mediaReady=message.ready;if(a.mediaReady)ui.hideModal();self.updatePhone();}
    else if(message.type==='state'){a.mediaReady=message.media_ready;if(a.mediaReady)ui.hideModal();a.owner=message.owner;self.state=message.state;self.updatePhone();if(message.state.error&&message.state.error!==a.lastError){a.lastError=message.state.error;self.notice(reasons[message.state.error]||message.state.error,true);}}}catch(e){self.notice(_('Invalid gateway response.'),true);}};
   return pc.createOffer().then(function(offer){current();return pc.setLocalDescription(offer);}).then(function(){return gather(pc);}).then(function(){current();return offerRPC(pc.localDescription.sdp,a.slot);}).then(checked).then(function(answer){a.session=answer.id;if(a.closed){closeRPC(a.session).catch(function(){});current();}return pc.setRemoteDescription({type:'answer',sdp:answer.sdp});});
  }).catch(function(error){var wasCurrent=self.attempt===a;self.cleanup(a);if(wasCurrent){ui.hideModal();self.notice(error.name==='NotAllowedError'?_('Microphone access was denied. No call was started.'):error.message||_('Cannot prepare web audio.'),true);}});
 },
 command:function(method,extra){
  var a=this.attempt,self=this;if(!a||!a.ready||a.closed||!a.dc||a.dc.readyState!=='open'){this.notice(_('Connect the microphone and media first.'),true);return Promise.reject(new Error('not_connected'));}
  if(Object.keys(a.pending).length>=8||a.dc.bufferedAmount>65536)return Promise.reject(new Error(_('The media control channel is busy.')));
  var seq=++a.seq,request=Object.assign({seq:seq,method:method,slot:a.slot},extra||{});
  return new Promise(function(resolve,reject){var timer=window.setTimeout(function(){delete a.pending[seq];reject(new Error(_('Call result is unconfirmed. The web connection was closed to avoid leaving a call running.')));self.cleanup(a);},15000);a.pending[seq]={resolve:resolve,reject:reject,timer:timer};try{a.dc.send(JSON.stringify(request));}catch(e){window.clearTimeout(timer);delete a.pending[seq];reject(e);}}).catch(function(err){self.notice(err.message,true);throw err;});
 },
 stopDurationTimer:function(){
  if(this.durationTimer!=null)window.clearTimeout(this.durationTimer);this.durationTimer=null;
 },
 paintDuration:function(){
  this.stopDurationTimer();if(!this.durationClock||this.clockDisposed)return;
  var elapsed=Math.max(0,window.performance.now()-this.durationClock.started),seconds=Math.floor(elapsed/1000),hours=Math.floor(seconds/3600);
  var parts=[String(Math.floor(seconds/60)%60).padStart(2,'0'),String(seconds%60).padStart(2,'0')];if(hours)parts.unshift(String(hours).padStart(2,'0'));
  dom.content(this.duration,parts.join(':'));
  // This updates visible text only: no state request, AT query or background poll.
  if(!document.hidden)this.durationTimer=window.setTimeout(L.bind(this.paintDuration,this),1000-elapsed%1000);
 },
 syncDuration:function(id){
  if(this.clockDisposed)return;
  if(!id){this.stopDurationTimer();this.durationClock=null;return;}
  if(!this.durationClock||this.durationClock.id!==id)this.durationClock={id:id,started:window.performance.now()};
  this.paintDuration();
 },
 disposeDuration:function(){
  this.clockDisposed=true;this.stopDurationTimer();this.durationClock=null;document.removeEventListener('visibilitychange',this.durationVisibility);
  this.phoneDisposed=true;this.incomingHandoff=null;if(this.incomingHashHandler&&window.removeEventListener)window.removeEventListener('hashchange',this.incomingHashHandler);
  window.clearTimeout(this.contactTimer);this.contactGeneration++;
  if(this.contactFocus&&window.removeEventListener)window.removeEventListener('focus',this.contactFocus);
 },
 matchContact:function(number,immediate){
  number=String(number||'').trim();if(number===this.contactNumber)return;
  this.contactNumber=number;var self=this,g=++this.contactGeneration;
  window.clearTimeout(this.contactTimer);this.contactName.hidden=true;this.contactName.setAttribute('title','');dom.content(this.contactName,'');
  if(!number)return;
  function lookup(){
   contactLookup(number).then(checked).then(function(value){
    if(self.phoneDisposed||g!==self.contactGeneration)return;
    var name=typeof value.name==='string'?value.name:'';
    dom.content(self.contactName,name);self.contactName.setAttribute('title',name);self.contactName.hidden=!name;
   }).catch(function(){}); // A missing contact store must never block calling.
  }
  if(immediate)lookup();else this.contactTimer=window.setTimeout(lookup,200);
 },
 updatePhone:function(){
  this.maybeAnswerIncoming();
  if(!this.connection)return;var a=this.attempt,ready=!!(a&&a.ready&&a.mediaReady&&!a.closed),state=this.state||{},call=state.call,owned=!!(a&&call&&call.owner===a.owner),slot=a?a.slot:Number(this.slot.value);
  this.syncDuration(owned&&call.active?call.id:null);
  this.slot.disabled=!!a;this.connectButton.disabled=!!a;this.disconnectButton.disabled=!a;this.dial.disabled=!ready||!state.ready||!!call;this.number.disabled=!!call;
  dom.content(this.connection,[E('span',{class:'e5sip-badge '+(ready?'good':'')},ready?_('Connected'):a?_('Connecting…'):_('Disconnected'))]);
  dom.content(this.audioHelp,ready?_('Microphone connected. Ready for calls.'):a?_('Waiting for microphone permission and audio connection…'):_('Choose a slot and connect your microphone.'));
  this.callHero.classList.toggle('is-active',owned&&call.active);
  var incoming=(state.calls||[]).find(function(c){return c.card===slot&&c.direction==='incoming'&&(c.state==='ringing-in'||c.state==='waiting');});this.incoming=incoming;
  if(owned&&call.number)this.number.value=call.number;
  this.matchContact(owned?(call.number||this.number.value):incoming?incoming.number:this.number.value,owned||!!incoming);
  this.answer.disabled=!ready||!incoming||(!!call&&(!call.incoming||call.active||call.local));this.hangup.disabled=!ready||!owned;
  if(owned)dom.content(this.callStatus,[E('strong',{},call.active?[_('In call'),' · ',this.duration]:_('Preparing call…')),E('small',{},slotLabel(call.slot))]);
  else if(incoming){dom.content(this.callStatus,[E('strong',{},_('Incoming call')),E('span',{},incoming.number||_('Anonymous')),E('small',{},slotLabel(slot))]);if(a&&a.lastRing!==incoming.id){a.lastRing=incoming.id;this.ring(a);}}
  else dom.content(this.callStatus,[E('strong',{},!ready?_('Disconnected'):call?_('Another client is using the call'):_('Ready for calls')),E('small',{},slotLabel(slot))]);
  (this.tones||[]).forEach(function(b,index){b.disabled=call?(!ready||!owned||!call.active):(index===9||index===11);});
  this.dial.hidden=!!incoming||owned;this.answer.hidden=!incoming;this.hangup.hidden=!owned;
  this.clearNumber.disabled=!!call||!this.number.value;
  var r=this.recording||{};this.recordButton.hidden=!owned||!call.active;this.recordButton.disabled=!!r.busy&&(!r.active||r.call_id!==(call&&call.id));dom.content(this.recordButton,r.active?_('Stop recording'):_('Start recording'));this.recordButton.classList.toggle('e5sip-recording',!!r.active);
  if(owned&&!call.incoming&&!call.active&&!call.early_media)this.sounds.ringback();else this.sounds.stopRingback();
  if(this.lastOwnedCall&&!owned)this.sounds.ended();this.lastOwnedCall=owned?call.id:null;

 },
 ring:function(){this.sounds.incoming();},
 paintLevel:function(key,value){
  var item=this.audioMeters&&this.audioMeters[key];if(!item)return;
  var enabled=key==='input'?this.microphoneEnabled:this.speakerEnabled&&!this.remote.muted&&this.remote.volume!==0;
  var running=value.running&&(key!=='output'||!this.remote.paused);
  var db=value.db;if(key==='output'&&typeof this.remote.volume==='number'&&this.remote.volume>0)db+=20*Math.log10(this.remote.volume);
  item.level=enabled&&value.available&&running?Math.max(0,Math.min(100,(db+60)/60*100)):0;
  var description=!enabled?_('Muted'):!value.available?_('No audio track'):!running?_('Meter paused'):!isFinite(db)?_('No signal'):Math.round(db)+' dBFS';
  item.fill.style.transform='scaleX('+item.level/100+')';
  item.bar.setAttribute('aria-valuenow',String(Math.round(item.level)));item.bar.setAttribute('aria-valuetext',description);
  dom.content(item.value,description);
 },
 syncAudio:function(){
  if(!this.remote)return;var a=this.attempt;
  this.remote.muted=!this.speakerEnabled;this.sounds.setMuted(!this.speakerEnabled);
  if(a&&a.stream)a.stream.getAudioTracks().forEach(function(t){t.enabled=this.microphoneEnabled;},this);
  dom.content(this.microphoneToggle,this.microphoneEnabled?_('Mute microphone'):_('Enable microphone'));
  dom.content(this.speakerToggle,this.speakerEnabled?_('Mute speaker'):_('Enable speaker'));
  this.microphoneToggle.setAttribute('aria-pressed',String(!this.microphoneEnabled));this.speakerToggle.setAttribute('aria-pressed',String(!this.speakerEnabled));
  if(a&&a.levels){a.levels.enable('input',this.microphoneEnabled);a.levels.enable('output',this.speakerEnabled&&!this.remote.paused&&this.remote.volume!==0);}
 },
 consumeDial:function(){
  var match=/^#e5sip-dial=([^&]+)$/.exec(window.location.hash||'');if(!match||this.phoneDisposed)return;
  try{var number=decodeURIComponent(match[1]);if(!/^\+?[0-9]{3,20}$/.test(number))return;if(this.state&&this.state.call){this.notice(_('Finish the current call before choosing another number.'),true);return;}this.number.value=number;this.updatePhone();if(window.history&&window.history.replaceState)window.history.replaceState(null,'',window.location.pathname+window.location.search);}catch(e){}
 },
 render:function(){
  this.phoneDisposed=false;
  var self=this;this.clockDisposed=false;this.stopDurationTimer();this.durationClock=null;if(this.durationVisibility)document.removeEventListener('visibilitychange',this.durationVisibility);this.sounds=mediaui.sounds();this.recording={};this.feedback=E('div',{class:'e5sip-notice',hidden:true,role:'status'});this.connection=E('div',{class:'e5sip-connection-state'});this.callStatus=E('div',{class:'e5sip-call-status','aria-live':'polite'});
  this.duration=E('span',{class:'e5sip-call-duration',role:'timer','aria-live':'off','aria-label':_('Call duration')},'00:00');
  this.audioHelp=E('p',{class:'e5sip-audio-help e5sip-muted'});this.callHero=E('div',{class:'e5sip-call-hero'},[E('span',{class:'e5sip-call-avatar','aria-hidden':'true'},[icon('phone')]),this.callStatus]);
  this.durationVisibility=L.bind(this.paintDuration,this);document.addEventListener('visibilitychange',this.durationVisibility);
  this.slot=E('select',{'aria-label':_('Slot')},[0,1].map(function(slot){return E('option',{value:slot},slotLabel(slot));}));this.slot.value='0';this.slot.addEventListener('change',function(){self.updatePhone();});
  this.connectButton=button(_('Connect microphone'),function(){self.sounds.prime();return self.connect();},true);this.disconnectButton=button(_('Disconnect'),function(){self.cleanup(self.attempt);});
  this.number=E('input',{type:'tel',placeholder:_('Phone number'),autocomplete:'off',maxlength:21,id:'e5sip-phone-number','aria-label':_('Phone number')});
  this.contactGeneration=0;this.contactNumber=null;this.contactName=E('span',{class:'e5sip-label e5sip-phone-contact',hidden:true});
  this.contactFocus=function(){self.contactNumber=null;self.updatePhone();};window.addEventListener('focus',this.contactFocus);
  this.dial=button([icon('phone'),E('span',{},_('Dial'))],function(){self.sounds.prime();if(!/^\+?[0-9]{3,20}$/.test(self.number.value.trim())){self.notice(_('Enter a valid phone number.'),true);return;}self.command('dial',{number:self.number.value.trim()}).catch(function(){});},true);
  this.answer=button([icon('phone'),E('span',{},_('Answer'))],function(){if(self.incoming)self.command('answer',{id:self.incoming.id}).catch(function(){});},true);
  this.hangup=button([icon('hangup'),E('span',{},_('Hang up'))],function(){var call=self.state&&self.state.call;if(call)self.command('hangup',{id:call.id}).catch(function(){});});this.hangup.classList.toggle('e5sip-danger',true);
  var letters={'2':'ABC','3':'DEF','4':'GHI','5':'JKL','6':'MNO','7':'PQRS','8':'TUV','9':'WXYZ'};
  this.tones='123456789*0#'.split('').map(function(tone){return button([E('span',{class:'e5sip-key-number'},tone),E('span',{class:'e5sip-key-letters','aria-hidden':'true'},letters[tone]||'')],function(){self.sounds.key(tone);var call=self.state&&self.state.call;if(call)self.command('dtmf',{id:call.id,tone:tone}).catch(function(){});else if(self.number.value.length<21){self.number.value+=tone;self.updatePhone();}},false,{'aria-label':tone});});
  this.clearNumber=button(_('Clear number'),function(){self.number.value='';self.updatePhone();});
  this.recordButton=button(_('Start recording'),function(){var call=self.state&&self.state.call;if(!call)return;self.command(self.recording.active?'record_stop':'record_start',{id:call.id}).catch(function(){});});
  this.number.addEventListener('input',function(){self.updatePhone();});
  this.number.addEventListener('keydown',function(event){if(event.key==='Enter'&&!self.dial.disabled&&!self.dial.hidden){event.preventDefault();self.dial.click();}});
  this.remote=E('audio',{autoplay:true,controls:true,playsinline:true,'aria-label':_('Call audio')});
  this.microphoneEnabled=true;this.speakerEnabled=true;this.audioMeters={};
  this.microphoneToggle=button(_('Mute microphone'),function(){self.microphoneEnabled=!self.microphoneEnabled;if(self.attempt&&self.attempt.levels)self.attempt.levels.resume();self.syncAudio();});
  this.speakerToggle=button(_('Mute speaker'),function(){self.speakerEnabled=!self.speakerEnabled;if(self.attempt&&self.attempt.levels)self.attempt.levels.resume();self.syncAudio();if(self.speakerEnabled&&self.remote.srcObject)self.remote.play().catch(function(){self.notice(_('Tap the audio player to allow call playback.'),false);});});
  ['play','pause','volumechange'].forEach(function(name){self.remote.addEventListener(name,function(){var a=self.attempt;if(a&&a.levels)a.levels.enable('output',self.speakerEnabled&&!self.remote.muted&&!self.remote.paused&&self.remote.volume!==0);});});
  var meters=E('div',{class:'e5sip-audio-meters'},['input','output'].map(function(key){
   var label=key==='input'?_('Microphone input'):_('Speaker output'),fill=E('span',{class:'e5sip-level-fill','aria-hidden':'true'});
   var bar=E('div',{class:'e5sip-level-track',role:'meter','aria-valuemin':0,'aria-valuemax':100,'aria-valuenow':0,'aria-label':label},[fill]),value=E('span',{class:'e5sip-level-value'},_('No audio track'));
   self.audioMeters[key]={bar:bar,fill:fill,value:value,level:0};
   return E('div',{class:'e5sip-audio-meter'},[E('div',{class:'e5sip-level-heading'},[E('span',{},label),value]),bar,key==='input'?self.microphoneToggle:self.speakerToggle]);
  }));
  this.syncAudio();
  var root=E('div',{class:'e5sip e5sip-phone'},[
   sipui.stylesheet(),
   sipui.header(_('Web phone'),_('Use this browser microphone and speaker for cellular calls.'),[E('a',{class:'e5sip-phone-jump',href:'#e5sip-phone-audio'},[icon('mic'),E('span',{},_('Audio connection'))])]),this.feedback,
   E('div',{class:'e5sip-phone-grid'},[
    E('section',{class:'e5sip-panel e5sip-dialer'},[
     this.callHero,
     E('div',{class:'e5sip-number-field'},[
      E('div',{class:'e5sip-number-heading'},[E('label',{class:'e5sip-label',for:'e5sip-phone-number',title:_('Phone number')},_('Phone number')),this.contactName]),
      E('div',{class:'e5sip-number-input'},[this.number,this.clearNumber])
     ]),
     E('div',{class:'e5sip-keypad'},this.tones),
     E('p',{class:'e5sip-keypad-hint'},_('Enter a number here. During a call, the keys send touch tones.')),
     E('div',{class:'e5sip-call-actions'},[this.dial,this.answer,this.hangup]),
     E('div',{class:'e5sip-phone-shortcuts'},[
      E('a',{class:'cbi-button cbi-button-neutral',href:L.url('admin/services/e5-sip/contacts')},[icon('contacts'),E('span',{},_('Contacts'))]),
      E('a',{class:'cbi-button cbi-button-neutral',href:L.url('admin/services/e5-sip/history')},[icon('history'),E('span',{},_('Call history'))])
     ])
    ]),
    E('aside',{class:'e5sip-phone-side'},[
     E('section',{class:'e5sip-panel e5sip-audio-setup',id:'e5sip-phone-audio'},[
      E('div',{class:'e5sip-audio-heading'},[E('h3',{},[icon('mic'),E('span',{},_('Audio connection'))]),this.connection]),this.audioHelp,
      E('label',{class:'e5sip-field'},[E('span',{class:'e5sip-label'},_('Slot')),this.slot]),
      E('div',{class:'e5sip-actions'},[this.connectButton,this.disconnectButton]),
      meters,
      E('details',{class:'e5sip-playback'},[E('summary',{},_('Call audio')),this.remote,E('p',{class:'e5sip-muted'},_('Listen through this browser speaker or headset.'))]),
      E('details',{class:'e5sip-call-guide'},[
       E('summary',{},_('Before calling')),
       E('p',{class:'e5sip-muted'},_('HTTPS and microphone permission are required. No cellular call starts during media preparation.')),
       E('ol',{class:'e5sip-guide'},[E('li',{},_('Choose the slot used for this call.')),E('li',{},_('Connect the microphone and allow browser access.')),E('li',{},_('Wait for Connected, then dial or answer a call.'))]),
       E('p',{class:'e5sip-muted'},_('Calls use the selected slot; data networking is unchanged.'))
      ]),
      E('div',{class:'e5sip-phone-recordings'},[this.recordButton,E('a',{href:L.url('admin/services/e5-sip/recordings')},_('Manage recordings')),E('small',{class:'e5sip-muted'},_('Keep this page open during the call.'))])
     ])
    ])
   ])
  ]);
  this.incomingHashHandler=function(){self.consumeIncoming();self.consumeDial();};window.addEventListener('hashchange',this.incomingHashHandler);this.consumeIncoming();this.consumeDial();
  window.addEventListener('pagehide',function(){self.cleanup(self.attempt);self.sounds.destroy();self.disposeDuration();},{once:true});if(window.MutationObserver){var mounted=false,observer=new window.MutationObserver(function(){if(root.isConnected)mounted=true;else if(mounted){self.cleanup(self.attempt);self.sounds.destroy();self.disposeDuration();observer.disconnect();}});observer.observe(document.body,{childList:true,subtree:true});}this.updatePhone();return root;
 }
});
