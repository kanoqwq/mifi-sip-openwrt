'use strict';
'require view';
'require rpc';
'require ui';
'require dom';
'require e5-sip.ui as sipui';

var api={},schema={api_status:[],api_settings:['enabled'],api_key_create:['name','scopes','slots','expires'],api_key_edit:['id','name','scopes','slots','expires'],api_key_update:['id','enabled'],api_key_rotate:['id'],api_key_delete:['id']};
Object.keys(schema).forEach(function(method){api[method]=rpc.declare({object:'e5-sip',method:method,params:schema[method]});});
var button=sipui.button,field=sipui.field;
var reasons={api_unavailable:_('Start the gateway from Overview before managing API access.'),gateway_not_running:_('Start the gateway from Overview before managing API access.'),invalid_api_key:_('Enter a name, at least one permission and one slot. The optional expiry must be in the future.'),too_many_api_keys:_('A maximum of 32 API keys is supported.'),api_key_not_found:_('This key no longer exists. Refresh the page.'),invalid_request:_('Invalid request. Refresh the page and try again.')};
var permissions={
 'status.read':_('Read service status'),'events.read':_('Subscribe to events'),'sms.read':_('Read SMS'),'sms.write':_('Send SMS'),'calls.read':_('Read call state'),'calls.write':_('Control calls and WebRTC'),
 'mailbox.read':_('Read voicemail'),'mailbox.write':_('Manage voicemail'),'recordings.read':_('Read call recordings'),'recordings.write':_('Manage call recordings')
};
function checked(r){if(!r||r.error)throw new Error(reasons[r&&r.error]||r&&r.error||_('Gateway did not answer.'));return r;}
function when(value,fallback){return value?new Date(value).toLocaleString():fallback||_('Never');}
var activeModal=null;
function modal(title,body){activeModal={title:title,body:body};sipui.modal(title,body);}
function hide(){activeModal=null;ui.hideModal();}

return view.extend({
 handleSave:null,handleSaveApply:null,handleReset:null,
 notify:function(message,error){this.feedback.hidden=false;this.feedback.classList.toggle('warn',!!error);dom.content(this.feedback,[E('span',{},message),button(_('Close'),L.bind(function(){this.feedback.hidden=true;},this))]);},
 busy:function(title,operation){var self=this,previous=activeModal;if(this.working)return Promise.reject(new Error(_('An operation is already in progress.')));this.working=true;modal(title,[E('div',{class:'e5sip-progress'},[E('span',{class:'spinning'}),E('p',{},_('Please wait…'))])]);return Promise.resolve().then(operation).then(checked).then(function(r){self.working=false;hide();return r;}).catch(function(e){self.working=false;hide();if(previous)modal(previous.title,previous.body);self.notify(e.message,true);throw e;});},
 refresh:function(){var self=this,generation=this.generation=(this.generation||0)+1;return api.api_status().then(checked).then(function(result){if(generation!==self.generation)return;self.state=result;self.enabled.disabled=false;self.enabled.checked=result.enabled;dom.content(self.stateLabel,result.enabled?_('Enabled'):_('Disabled'));self.add.disabled=result.keys.length>=32;self.drawKeys(result.keys);}).catch(function(e){if(generation!==self.generation)return;self.enabled.disabled=true;self.add.disabled=true;dom.content(self.stateLabel,_('Unavailable'));self.notify(e.message,true);});},
 changeEnabled:function(){var self=this,value=this.enabled.checked;function apply(){self.busy(_('Saving API settings…'),function(){return api.api_settings(value);}).then(function(){self.notify(_('API settings saved.'));self.refresh();}).catch(function(){self.enabled.checked=!!(self.state&&self.state.enabled);});}
  if(!value){modal(_('Disable Open API?'),[E('p',{},_('API event streams and API-owned calls will close. Existing SIP and voicemail settings are kept.')),E('div',{class:'e5sip-dialog-footer'},[button(_('Cancel'),function(){self.enabled.checked=!!(self.state&&self.state.enabled);hide();}),button(_('Disable'),apply,true)])]);}else apply();
 },
 copy:function(value){var self=this;if(!window.navigator.clipboard){this.notify(_('Copy failed. Select and copy the value manually.'),true);return;}window.navigator.clipboard.writeText(value).then(function(){self.notify(_('Copied.'));}).catch(function(){self.notify(_('Copy failed. Select and copy the value manually.'),true);});},
 showToken:function(value){var self=this,token=E('input',{type:'password',readonly:true,value:value,'aria-label':_('API key')}),show=E('input',{type:'checkbox'});show.addEventListener('change',function(){token.type=show.checked?'text':'password';});modal(_('Save this API key'),[
  E('p',{},_('The complete key is shown only once. Store it in your application secrets; it is not a LuCI password.')),token,
  E('div',{class:'e5sip-actions'},[E('label',{class:'e5sip-inline'},[show,_('Show key')]),button(_('Copy key'),function(){self.copy(value);})]),
  E('div',{class:'e5sip-dialog-footer'},[button(_('Close'),hide)])
 ]);},
 editKey:function(key){
  var self=this,name=E('input',{type:'text',maxlength:128,value:key?key.name:''}),expiry=E('input',{type:'datetime-local'}),slots=[0,1].map(function(slot){var n=E('input',{type:'checkbox'});n.checked=key?key.slots.indexOf(slot)>=0:slot===0;return n;}),scopes=Object.keys(permissions).map(function(scope){var n=E('input',{type:'checkbox'});n.checked=key?key.scopes.indexOf(scope)>=0:scope==='status.read'||scope==='events.read'||scope==='calls.read'||scope==='sms.read';return {name:scope,node:n};});
  if(key&&key.expires){var date=new Date(key.expires);expiry.value=new Date(date.getTime()-date.getTimezoneOffset()*60000).toISOString().slice(0,16);}
  function save(){var granted=scopes.filter(function(v){return v.node.checked;}).map(function(v){return v.name;}),allowed=slots.map(function(n,i){return n.checked?i:null;}).filter(function(v){return v!==null;}),end=expiry.value?new Date(expiry.value):null;
   if(!name.value.trim()||!granted.length||!allowed.length||(end&&(!isFinite(end.getTime())||end.getTime()<=Date.now()))){self.notify(reasons.invalid_api_key,true);return;}
   var expires=end?end.toISOString():'';self.busy(key?_('Saving key…'):_('Creating key…'),function(){return key?api.api_key_edit(key.id,name.value.trim(),granted,allowed,expires):api.api_key_create(name.value.trim(),granted,allowed,expires);}).then(function(r){self.refresh();if(r.token)self.showToken(r.token);else self.notify(_('Key updated. Clients must reconnect.'));}).catch(function(){});
  }
  modal(key?_('Edit API key'):_('Create API key'),[
   E('div',{class:'e5sip-fields'},[field(_('Application name'),name),field(_('Expires at'),expiry,_('Leave blank for no expiry.'))]),
   E('h4',{},_('Allowed slots')),E('div',{class:'e5sip-actions'},slots.map(function(n,i){return E('label',{class:'e5sip-inline'},[n,i===0?_('Slot 0 (IMEI1)'):_('Slot 1 (IMEI2)')]);})),
   E('h4',{},_('Permissions')),E('div',{class:'e5sip-api-permissions'},scopes.map(function(v){return E('label',{class:'e5sip-inline'},[v.node,E('span',{},[permissions[v.name],E('small',{},v.name)])]);})),
   E('p',{class:'e5sip-muted'},_('Event access also requires the matching read permission. Sending SMS, controlling calls and changing voicemail require explicit write permissions.')),
   E('div',{class:'e5sip-dialog-footer'},[button(_('Cancel'),hide),button(_('Save'),save,true)])
  ]);
 },
 actionKey:function(key,action){var self=this;var title=action==='rotate'?_('Rotate API key?'):action==='delete'?_('Delete API key?'):key.enabled?_('Disable API key?'):_('Enable API key?');modal(title,[
  E('strong',{},key.name),E('p',{},action==='rotate'?_('The old key will stop working. Save the replacement and update your client.'):_('Revoking access closes its event streams and API-owned calls. It does not change the modem slot.')),
  E('div',{class:'e5sip-dialog-footer'},[button(_('Cancel'),hide),button(_('Continue'),function(){self.busy(_('Updating API key…'),function(){return action==='rotate'?api.api_key_rotate(key.id):action==='delete'?api.api_key_delete(key.id):api.api_key_update(key.id,!key.enabled);}).then(function(r){self.refresh();if(r.token)self.showToken(r.token);else self.notify(_('API key updated.'));}).catch(function(){});},true)])
 ]);},
 drawKeys:function(keys){var self=this;dom.content(this.keyList,keys.length?keys.map(function(k){var expired=k.expires&&new Date(k.expires).getTime()<=Date.now();return E('article',{class:'e5sip-account'},[
  E('div',{class:'e5sip-account-title'},[E('strong',{},k.name),sipui.badge(expired?_('Expired'):k.enabled?_('Enabled'):_('Disabled'),k.enabled&&!expired?'good':'')]),
  E('p',{class:'e5sip-muted'},k.slots.map(function(slot){return slot===0?_('Slot 0 (IMEI1)'):_('Slot 1 (IMEI2)');}).join(' · ')),
  E('div',{class:'e5sip-api-scope-list'},k.scopes.map(function(scope){return E('code',{},scope);})),
  E('dl',{class:'e5sip-api-key-details'},[E('dt',{},_('Created')),E('dd',{},when(k.created)),E('dt',{},_('Expires at')),E('dd',{},when(k.expires,_('No expiry'))),E('dt',{},_('Last used')),E('dd',{},when(k.last_used,_('Not used yet')))]),
  E('div',{class:'e5sip-actions e5sip-row-actions'},[button(_('Edit'),function(){self.editKey(k);}),button(k.enabled?_('Disable'):_('Enable'),function(){self.actionKey(k,'toggle');}),button(_('Rotate key'),function(){self.actionKey(k,'rotate');}),button(_('Delete'),function(){self.actionKey(k,'delete');})])
 ]);}):[E('div',{class:'e5sip-empty'},_('No API keys. Create a key for each application.'))]);},
 downloadSchema:function(){var self=this;this.busy(_('Preparing download…'),function(){return window.fetch(L.resource('e5-sip/openapi.json'),{cache:'no-store'}).then(function(r){if(!r.ok)throw new Error(_('The operation could not be completed.'));return r.json();}).then(function(schema){schema.servers=[{url:self.baseURL.replace(/\/v1$/,'')}];return {ok:true,schema:schema};});}).then(function(r){var link=E('a',{download:'e5-sip-openapi.json',href:window.URL.createObjectURL(new Blob([JSON.stringify(r.schema,null,2)],{type:'application/json'}))});document.body.appendChild(link);link.click();link.remove();window.setTimeout(function(){window.URL.revokeObjectURL(link.href);},10000);}).catch(function(){});},
 documentation:function(){var self=this,base=new URL(window.location.href);base.protocol='https:';base.pathname='/cgi-bin/e5-sip-api/v1';base.search='';base.hash='';var address=this.baseURL=base.href;
  var endpoints=[['GET /status','status.read',_('Service readiness')],['GET /events','events.read',_('Live call, SMS and voicemail events')],['GET /sms','sms.read',_('Read messages from allowed slots')],['POST /sms','sms.write',_('Submit an SMS once')],['POST /media/sessions','calls.write',_('Create an encrypted WebRTC session')],['POST /calls/{action}','calls.write',_('Dial, answer, hang up or send DTMF')],['GET /operations/{id}','',_('Check an accepted operation')],['GET /mailbox/settings','mailbox.read',_('Read voicemail settings')],['PUT /mailbox/settings/{slot}','mailbox.write',_('Change one slot voicemail settings')],['GET /mailbox/messages','mailbox.read',_('List and download voicemail')],['PATCH /mailbox/messages/{id}','mailbox.write',_('Edit message title, notes and read state')],['DELETE /mailbox/messages/{id}','mailbox.write',_('Delete a voicemail message')],['POST /mailbox/greetings/{slot}/uploads','mailbox.write',_('Upload a greeting in ordered chunks')],['GET /recordings','recordings.read',_('List and download call recordings')]];
  var command='curl --cacert device-ca.pem -H "Authorization: Bearer $E5_API_KEY" "'+address+'/status"';var events='curl -N --cacert device-ca.pem -H "Authorization: Bearer $E5_API_KEY" "'+address+'/events"';
  return E('section',{class:'e5sip-panel e5sip-api-docs',hidden:true},[
   E('h3',{},_('API documentation')),field(_('Base URL'),E('input',{readonly:true,value:address})),
   E('p',{},_('Use HTTPS and Authorization: Bearer. Keys are never accepted in URLs. Trust the certificate from your device.')),
   E('div',{class:'e5sip-actions'},[button(_('Download OpenAPI schema'),function(){self.downloadSchema();}),E('a',{class:'cbi-button cbi-button-neutral',href:L.resource('e5-sip/client.py'),download:'e5_sip_client.py'},_('Download Python client'))]),
   E('h4',{},_('Connect an application or AI')),E('ol',{},[E('li',{},_('Enable Open API and create a key with the required permissions and slots.')),E('li',{},_('Import the OpenAPI schema or use the Python client. Store the key outside prompts and source code.')),E('li',{},_('Keep one SSE connection open. Reconnect with last_event_id to resume; a reset event requires a fresh snapshot.'))]),
   E('h4',{},_('Read status')),E('pre',{},E('code',{},command)),E('h4',{},_('Subscribe to events')),E('pre',{},E('code',{},events)),
   E('p',{class:'e5sip-muted'},_('SSE is event driven. Streams reconnect after 40 seconds to respect the existing web server limits; no AT polling is added. One stream per key, two per device.')),
   E('h4',{},_('Safe retries')),E('p',{},_('SMS and call actions require a unique request_id in JSON. Retry the same intent with the same ID; changing its content returns a conflict. A 202 response means accepted, not delivered or connected.')),
   E('p',{},_('Check the operation result or wait for operation.completed. An uncertain result must be checked before trying a new request ID.')),
   E('h4',{},_('Call audio')),E('p',{},_('Create a WebRTC session with a PCMU audio track and the e5sip-control data channel before dialing or answering. REST and data-channel commands share the existing call owner.')),
   E('p',{},_('Only calls owned by this API session can be controlled. Key revocation closes its sessions. Media readiness and the selected slot are checked before every action.')),
   E('div',{class:'e5sip-api-table'},[E('table',{},[E('thead',{},E('tr',{},[E('th',{},_('Endpoint')),E('th',{},_('Permission')),E('th',{},_('Purpose'))])),E('tbody',{},endpoints.map(function(v){return E('tr',{},[E('td',{},E('code',{},v[0])),E('td',{},E('code',{},v[1])),E('td',{},v[2])]);}))])]),
   E('p',{class:'e5sip-muted'},_('The schema includes all parameters, response types, audio downloads, greeting uploads, permissions and event names.'))
  ]);
 },
 render:function(){var self=this;this.feedback=E('div',{class:'e5sip-notice',hidden:true,role:'status'});this.stateLabel=E('span',{},_('Loading…'));this.enabled=E('input',{type:'checkbox',role:'switch'});this.enabled.addEventListener('change',function(){self.changeEnabled();});this.add=button(_('Create API key'),function(){self.editKey(null);},true,{disabled:true});this.keyList=E('div',{class:'e5sip-account-grid'},[]);
  var settings=E('section',{class:'e5sip-panel'},[E('div',{class:'e5sip-heading'},[E('label',{class:'e5sip-toggle'},[this.enabled,E('span',{class:'e5sip-switch','aria-hidden':'true'}),E('span',{},_('Enable Open API'))]),this.stateLabel]),E('p',{class:'e5sip-muted'},_('Applications use separate keys. Permissions and allowed slots are enforced for every request and event.'))]),
  keys=E('section',{class:'e5sip-panel'},[E('div',{class:'e5sip-heading'},[E('h3',{},_('API keys')),this.add]),this.keyList]),docs=this.documentation(),keySection=E('div',{},[settings,keys]);
  function show(which){keySection.hidden=which!=='keys';docs.hidden=which!=='docs';tabs.forEach(function(n,i){n.classList.toggle('active',i===(which==='keys'?0:1));});}
  var tabs=[button(_('API keys'),function(){show('keys');}),button(_('Documentation'),function(){show('docs');})];tabs[0].classList.toggle('active',true);
  var root=E('div',{class:'e5sip e5sip-api'},[sipui.stylesheet(),sipui.header(_('Open API'),_('Connect applications and AI using scoped keys and live events.'),[button(_('Refresh'),function(){self.refresh();})]),this.feedback,E('div',{class:'e5sip-api-tabs'},tabs),keySection,docs]);this.refresh();return root;
 }
});
