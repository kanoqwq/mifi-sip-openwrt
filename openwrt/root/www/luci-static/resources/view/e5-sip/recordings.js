'use strict';
'require view';
'require rpc';
'require ui';
'require dom';
'require e5-sip.ui as sipui';
'require e5-sip.media as mediaui';

var api={},schema={recordings_save:['automatic'],recordings_list:['search','offset'],recordings_start:['id'],recordings_stop:['id'],recordings_edit:['id','title','note','read'],recordings_delete:['id'],recordings_audio:['id','offset']};
Object.keys(schema).forEach(function(method){api[method]=rpc.declare({object:'e5-sip',method:method,params:schema[method]});});
var errors={call_not_owned:_('There is no connected plugin call to record.'),recording_busy:_('A recording is already in progress.'),recording_not_owned:_('This recording has already stopped. Refresh the list.'),recording_finishing:_('The recording is being saved.'),recording_unavailable:_('Call recording is unavailable.'),mailbox_quota_exceeded:_('Recording storage is full. Download and remove old recordings first.'),mailbox_storage_full:_('Not enough storage to start recording.'),voicemail_requires_downlink_capture:_('The audio profile cannot isolate the two call directions.')};
function checked(v){if(!v||v.error)throw new Error(errors[v&&v.error]||v&&v.error||_('Gateway did not answer.'));return v;}
function slot(n){return n===0?_('Slot 0 (IMEI1)'):n===1?_('Slot 1 (IMEI2)'):_('Unknown slot');}
function resultState(n){return {saved:_('Saved'),recording:_('Recording…'),interrupted:_('Interrupted recording'),error:_('Recording error')}[n]||n;}
var activeDialog=null;
function modal(title,content){activeDialog={title:title,content:content};sipui.modal(title,[E('div',{class:'e5sip-dialog'},content)]);}
return view.extend({
 handleSave:null,handleSaveApply:null,handleReset:null,
 notify:function(message,error){this.feedback.hidden=false;this.feedback.classList.toggle('warn',!!error);dom.content(this.feedback,[E('span',{},message),sipui.button(_('Close'),L.bind(function(){this.feedback.hidden=true;},this))]);},
 busy:function(title,operation,restore){
  var previous=activeDialog;
  if(this.working)return Promise.reject(new Error(_('An operation is already in progress.')));
  this.working=true;modal(title,[E('div',{class:'e5sip-progress'},[E('span',{class:'spinning'}),E('p',{},_('Please wait…'))])]);
  var self=this;return Promise.resolve().then(operation).then(function(v){self.working=false;ui.hideModal();return v;}).catch(function(e){self.working=false;ui.hideModal();if(restore&&previous)modal(previous.title,previous.content);self.notify(e.message,true);throw e;});
 },
 refresh:function(){var self=this,g=++this.generation;return api.recordings_list(this.search.value.trim(),this.offset).then(checked).then(function(v){if(g!==self.generation||self.disposed)return;self.result=v;self.offset=v.offset;self.draw(v);}).catch(function(e){if(g===self.generation&&!self.disposed)self.notify(e.message,true);});},
 toggleRecording:function(){
  var self=this,v=this.result;if(!v)return;
  var stopping=!!v.recording.busy,id=stopping?v.recording.call_id:v.call&&v.call.id;if(!id)return;
  this.busy(stopping?_('Saving recording…'):_('Starting recording…'),function(){return (stopping?api.recordings_stop(id):api.recordings_start(id)).then(checked);}).then(function(){return self.refresh();}).catch(function(){self.refresh();});
 },
 audio:function(id,restore){
  var previous=activeDialog;
  var self=this,g=++this.audioGeneration,total=null,offset=0,parts=[];
  function next(){if(self.disposed||g!==self.audioGeneration)throw new Error(_('Download cancelled.'));return api.recordings_audio(id,offset).then(checked).then(function(v){if(self.disposed||g!==self.audioGeneration)throw new Error(_('Download cancelled.'));
   if(v.offset!==offset||!Number.isInteger(v.total)||v.total<44||v.total>57600044||v.data.length>32768||(total!==null&&v.total!==total))throw new Error(_('Audio changed during download. Try again.'));
   total=v.total;var bytes=window.atob(v.data),part=new Uint8Array(bytes.length);for(var i=0;i<bytes.length;i++)part[i]=bytes.charCodeAt(i);if(!part.length||offset+part.length>total)throw new Error(_('Incomplete audio download.'));
   parts.push(part);offset+=part.length;dom.content(self.downloadProgress,_('Loading audio…')+' '+Math.floor(offset*100/total)+'%');if(offset<total)return next();return new Blob(parts,{type:'audio/wav'});
  });}
  this.downloadProgress=E('p',{},_('Loading audio…'));modal(_('Loading audio…'),[this.downloadProgress,E('div',{class:'e5sip-dialog-footer'},[sipui.button(_('Cancel'),function(){self.audioGeneration++;if(restore&&previous)modal(previous.title,previous.content);else ui.hideModal();})])]);return Promise.resolve().then(next).finally(function(){if(g===self.audioGeneration){if(restore&&previous)modal(previous.title,previous.content);else ui.hideModal();}});
 },
 play:function(entry){
  var self=this,audio=E('audio',{controls:true,playsinline:true,hidden:true}),title=E('input',{type:'text',value:entry.title||'',maxlength:80}),note=E('textarea',{rows:4,maxlength:1000},entry.note||''),error=E('p',{class:'e5sip-notice warn',hidden:true});self.players.push(audio);
  function close(){mediaui.dispose(audio);if(audio.dataset.audioUrl)window.URL.revokeObjectURL(audio.dataset.audioUrl);ui.hideModal();}
  var play=sipui.button(_('Play'),function(){self.audio(entry.id,true).then(function(blob){
   if(audio.dataset.audioUrl)window.URL.revokeObjectURL(audio.dataset.audioUrl);var url=window.URL.createObjectURL(blob);self.urls.push(url);audio.dataset.audioUrl=url;audio.src=url;audio.hidden=false;return mediaui.enhance(audio,blob).then(function(){return audio.play();});
  }).catch(function(e){if(e.message!==_('Download cancelled.')){error.hidden=false;dom.content(error,e.name==='NotAllowedError'?_('Tap the audio player to allow call playback.'):e.message);}});},false,{disabled:entry.seconds<=0});
  modal(_('Call recording'),[E('p',{},slot(entry.slot)+' · '+(entry.number||_('Anonymous'))+' · '+new Date(entry.created).toLocaleString()),entry.error?E('p',{class:'e5sip-notice warn'},_('Recording did not complete normally. Saved audio is retained.')):'',error,audio,
   E('div',{class:'e5sip-fields'},[sipui.field(_('Title'),title),sipui.field(_('Duration'),E('span',{},Math.round(entry.seconds)+' '+_('sec')))]),sipui.field(_('Notes'),note),
   E('div',{class:'e5sip-actions'},[play,sipui.button(_('Download'),function(){self.download(entry);},false,{disabled:entry.seconds<=0})]),
   E('div',{class:'e5sip-dialog-footer'},[sipui.button(_('Close'),close),sipui.button(_('Save'),function(){self.busy(_('Saving message…'),function(){return api.recordings_edit(entry.id,title.value,note.value,true).then(checked);},true).then(function(){close();self.refresh();}).catch(function(){});},true)])]);
 },
 download:function(entry){var self=this;this.audio(entry.id).then(function(blob){var url=window.URL.createObjectURL(blob),a=E('a',{href:url,download:'call-slot-'+entry.slot+'-'+entry.id+'.wav'});document.body.appendChild(a);a.click();a.remove();window.setTimeout(function(){window.URL.revokeObjectURL(url);},10000);}).catch(function(e){if(e.message!==_('Download cancelled.'))self.notify(e.message,true);});},
 remove:function(entry){var self=this;modal(_('Delete recording'),[E('p',{},_('Delete this call recording and its notes? Download a copy first if you want to keep it.')),E('strong',{},entry.title||entry.number||slot(entry.slot)),E('div',{class:'e5sip-dialog-footer'},[sipui.button(_('Cancel'),ui.hideModal),sipui.button(_('Delete'),function(){self.busy(_('Deleting recording…'),function(){return api.recordings_delete(entry.id).then(checked);}).then(function(){self.refresh();}).catch(function(){});},true)])]);},
 draw:function(v){
  var self=this,c=v.call,r=v.recording;if(!this.autoSaving)this.automatic.checked=!!r.automatic;this.toggle.disabled=r.busy?!r.active:(!c||!c.active);dom.content(this.toggle,r.busy?_('Stop recording'):_('Start recording'));this.toggle.classList.toggle('e5sip-recording',r.active);
  dom.content(this.current,[sipui.badge(r.active?_('Recording…'):r.busy?_('Saving recording…'):c&&c.active?_('In call'):_('Idle'),r.active?'warn':c&&c.active?'good':''),c?E('span',{class:'e5sip-muted'},slot(c.slot)):'']);
  dom.content(this.count,String(v.total)+' '+_('recordings'));
  dom.content(this.rows,v.messages.length?v.messages.map(function(e){return E('article',{class:'e5sip-message'},[E('div',{class:'e5sip-message-body'},[E('div',{class:'e5sip-account-title'},[E('strong',{},e.title||e.number||_('Anonymous')),sipui.badge(resultState(e.state),e.state==='recording'?'warn':'')]),E('div',{class:'e5sip-message-meta'},[E('span',{},slot(e.slot)),E('time',{},new Date(e.created).toLocaleString()),E('span',{},Math.round(e.seconds)+' '+_('sec'))]),e.note?E('p',{class:'e5sip-record-note'},e.note):'']),E('div',{class:'e5sip-row-actions'},[
   sipui.button(_('Open'),function(){self.play(e);},true,{disabled:e.state==='recording'}),sipui.button(_('Download'),function(){self.download(e);},false,{disabled:e.state==='recording'||e.seconds<=0}),sipui.button(_('Delete'),function(){self.remove(e);},false,{disabled:e.state==='recording'})])]);}):E('div',{class:'e5sip-empty'},[E('strong',{},_('No call recordings.')),E('p',{},_('Start recording during a connected web or Linphone call.'))]));
  this.previous.disabled=v.offset===0;this.next.disabled=v.offset+v.messages.length>=v.total;
 },
 render:function(){
  var self=this;this.urls=[];this.players=[];this.offset=0;this.generation=0;this.audioGeneration=0;this.feedback=E('div',{class:'e5sip-notice',hidden:true,role:'status'});this.current=E('div',{class:'e5sip-header-status'});
  this.automatic=E('input',{type:'checkbox',role:'switch','aria-label':_('Automatic call recording')});this.automatic.addEventListener('change',function(){var wanted=self.automatic.checked;self.autoSaving=true;self.automatic.disabled=true;api.recordings_save(wanted).then(checked).then(function(){self.notify(_('Recording settings saved.'));}).catch(function(e){self.automatic.checked=!wanted;self.notify(e.message,true);}).finally(function(){self.autoSaving=false;self.automatic.disabled=false;self.refresh();});});
  this.toggle=sipui.button(_('Start recording'),function(){self.toggleRecording();},true,{disabled:true});this.count=E('span',{class:'e5sip-muted'},_('Loading messages…'));this.rows=E('div',{class:'e5sip-message-list'});
  this.search=E('input',{type:'search',placeholder:_('Search caller, title or notes'),'aria-label':_('Search recordings')});this.search.addEventListener('keydown',function(e){if(e.key==='Enter'){self.offset=0;self.refresh();}});
  this.previous=sipui.button(_('Previous'),function(){self.offset=Math.max(0,self.offset-25);self.refresh();});this.next=sipui.button(_('Next'),function(){self.offset+=25;self.refresh();});
  var root=E('div',{class:'e5sip e5sip-recordings'},[sipui.stylesheet(),sipui.header(_('Call recordings'),_('Record both directions of plugin calls and manage saved audio.'),[this.current,this.toggle]),this.feedback,
   sipui.panel(_('Automatic call recording'),_('Off by default. Record connected cellular calls automatically, including Linphone calls. Stopping manually keeps recording off for the rest of that call.'),[E('label',{class:'e5sip-toggle'},[this.automatic,E('span',{class:'e5sip-switch','aria-hidden':'true'}),E('span',{},_('Automatic call recording'))])]),
   sipui.panel(_('Recordings'),_('Recording ends with the call. Up to one hour per recording; storage quota is 64 MiB.'),[E('div',{class:'e5sip-heading'},[this.count,E('div',{class:'e5sip-toolbar'},[this.search,sipui.button(_('Search'),function(){self.offset=0;self.refresh();}),sipui.button(_('Refresh'),function(){self.refresh();})])]),this.rows,E('div',{class:'e5sip-pagination'},[this.previous,this.next])])]);
  window.addEventListener('pagehide',function(){self.disposed=true;self.players.forEach(function(p){mediaui.dispose(p);});self.audioGeneration++;self.urls.forEach(function(u){window.URL.revokeObjectURL(u);});},{once:true});this.refresh();return root;
 }
});
