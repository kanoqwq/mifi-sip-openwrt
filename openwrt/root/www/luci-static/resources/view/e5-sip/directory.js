'use strict';
'require view';
'require rpc';
'require ui';
'require dom';
'require e5-sip.ui as sipui';

var api={},schema={contacts_list:['search','offset'],contacts_save:['id','name','number','note'],contacts_delete:['id'],history_list:['search','offset'],history_delete:['id'],history_clear:[]};
Object.keys(schema).forEach(function(name){api[name]=rpc.declare({object:'e5-sip',method:name,params:schema[name]});});
var errors={phonebook_unavailable:_('Contacts and call history storage is unavailable.'),gateway_not_running:_('Start the gateway from Overview first.'),service_unavailable:_('Start the gateway from Overview first.'),contact_number_exists:_('This number already belongs to a contact.'),contacts_full:_('The contact list is full (500 contacts).'),invalid_contact:_('Enter a name and a valid phone number.'),contact_not_found:_('The contact no longer exists. Refresh the list.'),entry_not_found:_('The entry no longer exists. Refresh the list.'),history_call_active:_('An ongoing call cannot be deleted.')};
function checked(r){if(!r||r.error||r.ok===false)throw new Error(errors[r&&r.error]||r&&r.error||_('Gateway did not answer.'));return r;}
function number(value){return /^\+?[0-9]{3,20}$/.test(value||'');}
function slot(value){return value===0?_('Slot 0 (IMEI1)'):value===1?_('Slot 1 (IMEI2)'):_('Unknown slot');}
function duration(seconds){seconds=Math.max(0,seconds||0);return String(Math.floor(seconds/60)).padStart(2,'0')+':'+String(seconds%60).padStart(2,'0');}
function outcome(value){return {ringing:_('Ringing'),active:_('In call'),answered:_('Answered'),missed:_('Missed call'),not_answered:_('Not answered'),interrupted:_('Interrupted')}[value]||value;}
function contactIcon(name){return E('span',{class:'e5sip-contact-icon e5sip-contact-icon-'+name,'aria-hidden':'true'});}

return view.extend({
 handleSave:null,handleSaveApply:null,handleReset:null,
 notice:function(text,error){this.feedback.hidden=false;this.feedback.classList.toggle('warn',!!error);dom.content(this.feedback,[E('span',{},text),sipui.button(_('Close'),L.bind(function(){this.feedback.hidden=true;},this))]);},
 refresh:function(){
  window.clearTimeout(this.searchTimer);this.searchTimer=null;
  var self=this,g=++this.generation;this.refreshButton.disabled=true;
  return api[this.mode+'_list'](this.search.value.trim(),this.offset).then(checked).then(function(v){if(g!==self.generation||self.disposed)return;self.offset=v.offset;self.draw(v);if(v.warning)self.notice(_('Call history could not be saved. Check available device storage. Calling is unaffected.'),true);}).catch(function(e){if(g===self.generation&&!self.disposed)self.notice(e.message,true);}).finally(function(){if(g===self.generation&&!self.disposed)self.refreshButton.disabled=false;});
 },
 mutate:function(button,method,args,error){
  var self=this;if(button.disabled)return;button.disabled=true;
  if(error)error.hidden=true;
  return api[method].apply(null,args).then(checked).then(function(){
   if(self.disposed)return;
   ui.hideModal();self.notice(_('Saved.'));return self.refresh();
  }).catch(function(e){if(self.disposed)return;if(error){error.hidden=false;dom.content(error,e.message);}else self.notice(e.message,true);}).finally(function(){button.disabled=false;});
 },
 edit:function(entry){
  var self=this,e=entry||{},name=E('input',{type:'text',value:e.name||'',maxlength:80,autocomplete:'name'}),phone=E('input',{type:'tel',value:e.number||'',maxlength:64,autocomplete:'tel'}),note=E('textarea',{rows:3,maxlength:1000},e.note||''),error=E('p',{class:'e5sip-notice warn',hidden:true});
  var save=sipui.button(_('Save'),function(){
   if(!name.value.trim()||!phone.value.trim()){error.hidden=false;dom.content(error,_('Enter a name and a valid phone number.'));return;}
   return self.mutate(save,'contacts_save',[e.id||'',name.value,phone.value,note.value],error);
  },true);
  sipui.modal(e.id?_('Edit contact'):_('Add contact'),[E('div',{class:'e5sip-dialog'},[error,sipui.field(_('Name'),name),sipui.field(_('Phone number'),phone),sipui.field(_('Notes'),note),E('div',{class:'e5sip-dialog-footer'},[sipui.button(_('Cancel'),ui.hideModal),save])])]);
 },
 remove:function(entry){
  var self=this,error=E('p',{class:'e5sip-notice warn',hidden:true}),remove=sipui.button(_('Delete'),function(){return self.mutate(remove,self.mode+'_delete',[entry.id],error);},true);
  sipui.modal(_('Delete entry'),[error,E('p',{},_('Delete this entry? This cannot be undone.')),E('strong',{},entry.name||entry.number||_('Anonymous')),E('div',{class:'e5sip-dialog-footer'},[sipui.button(_('Cancel'),ui.hideModal),remove])]);
 },
 clear:function(){
  var self=this,error=E('p',{class:'e5sip-notice warn',hidden:true}),clear=sipui.button(_('Clear history'),function(){return self.mutate(clear,'history_clear',[],error);},true);
  sipui.modal(_('Clear history'),[error,E('p',{},_('Delete all completed call records? Contacts and ongoing calls are kept.')),E('div',{class:'e5sip-dialog-footer'},[sipui.button(_('Cancel'),ui.hideModal),clear])]);
 },
 dialLink:function(value){return E('a',{class:'cbi-button cbi-button-action',href:L.url('admin/services/e5-sip/phone')+'#e5sip-dial='+encodeURIComponent(value)},_('Use number'));},
 closeContactMenus:function(except){(this.contactMenus||[]).forEach(function(menu){if(menu!==except)menu.open=false;});},
 drawContacts:function(value){
  var self=this;this.closeContactMenus();this.contactMenus=[];
  this.contactPagination.hidden=value.total<=25;
  dom.content(this.contactPageRange,value.total?String(value.offset+1)+'–'+String(value.offset+value.entries.length)+' / '+String(value.total):'');
  dom.content(this.rows,value.entries.length?value.entries.map(function(entry){
   var name=entry.name||entry.number,initials=Array.from(name.trim()).slice(0,2).join('').toUpperCase(),tone=Array.from(name).reduce(function(n,c){return n+c.codePointAt(0);},0)%4;
   var identity=E('button',{type:'button',class:'e5sip-contact-identity',title:_('Edit contact'),click:function(){self.closeContactMenus();self.edit(entry);}},[
    E('span',{class:'e5sip-contact-avatar e5sip-contact-tone-'+tone,'aria-hidden':'true'},initials),
    E('span',{class:'e5sip-contact-copy'},[E('strong',{title:name},name),E('span',{class:'e5sip-contact-number',dir:'ltr'},entry.number)])
   ]);
   var call=E('a',{class:'e5sip-contact-call',href:L.url('admin/services/e5-sip/phone')+'#e5sip-dial='+encodeURIComponent(entry.number),title:_('Use number'),'aria-label':_('Open dialer')+' · '+name},[contactIcon('phone'),E('span',{},_('Open dialer'))]);
   var menu=E('details',{class:'e5sip-contact-menu'},[
    E('summary',{title:_('Contact actions'),'aria-label':_('Contact actions')+' · '+name},[contactIcon('more')]),
    E('div',{class:'e5sip-contact-menu-items'},[
     sipui.button([contactIcon('edit'),E('span',{},_('Edit'))],function(){self.closeContactMenus();self.edit(entry);}),
     sipui.button([contactIcon('delete'),E('span',{},_('Delete'))],function(){self.closeContactMenus();self.remove(entry);},false,{class:'cbi-button e5sip-danger'})
    ])
   ]);
   menu.addEventListener('toggle',function(){if(menu.open)self.closeContactMenus(menu);});self.contactMenus.push(menu);
   return E('article',{class:'e5sip-contact-row'},[identity,entry.note?E('p',{class:'e5sip-contact-note',title:entry.note},entry.note):E('span',{class:'e5sip-contact-note-empty'}),E('div',{class:'e5sip-contact-actions'},[call,menu])]);
  }):E('div',{class:'e5sip-contacts-empty'},[contactIcon('people'),E('strong',{},_('No contacts found.')),E('p',{class:'e5sip-muted'},_('Add a contact to keep frequently used numbers here.'))]));
 },
 contactsView:function(){
  var self=this;this.contactMenus=[];this.rows.className='e5sip-contact-list';this.search.placeholder=_('Search name or phone number');
  this.contactPageRange=E('span',{class:'e5sip-contact-page-range'});
  this.contactPagination=E('div',{class:'e5sip-contact-pagination',hidden:true},[this.contactPageRange,E('div',{class:'e5sip-contact-page-actions'},[this.previous,this.next])]);
  this.search.addEventListener('input',function(){window.clearTimeout(self.searchTimer);self.searchTimer=window.setTimeout(function(){if(!self.disposed){self.offset=0;self.refresh();}},250);});
  var root=E('div',{class:'e5sip e5sip-directory e5sip-contacts'},[
   sipui.stylesheet(),
   sipui.header(_('Contacts'),_('Your saved numbers, ready to call.'),[sipui.button([contactIcon('plus'),E('span',{},_('Add contact'))],function(){self.edit();},true)]),this.feedback,
   E('section',{class:'e5sip-contacts-surface'},[
    E('div',{class:'e5sip-contacts-toolbar'},[E('div',{class:'e5sip-contact-search'},[contactIcon('search'),this.search]),E('div',{class:'e5sip-contacts-toolbar-end'},[this.count,this.refreshButton])]),
    this.rows,this.contactPagination
   ]),
   E('p',{class:'e5sip-contact-footnote'},_('Selecting a number opens the dialer. Calls start only when you press Dial.'))
  ]);
  root.addEventListener('click',function(event){self.contactMenus.forEach(function(menu){if(!menu.contains(event.target))menu.open=false;});});
  root.addEventListener('keydown',function(event){if(event.key==='Escape')self.closeContactMenus();});
  window.addEventListener('pagehide',function(){self.disposed=true;self.generation++;window.clearTimeout(self.searchTimer);self.closeContactMenus();},{once:true});this.refresh();return root;
 },
 draw:function(value){
  var self=this,contacts=this.mode==='contacts';
  dom.content(this.count,String(value.total)+' '+(contacts?_('contacts'):_('call records')));
  this.previous.disabled=value.offset===0;this.next.disabled=value.offset+value.entries.length>=value.total;
  if(contacts){this.drawContacts(value);return;}
  var headings=[_('Caller / number'),_('Call details'),_('Duration'),_('Actions')];
  dom.content(this.rows,value.entries.length?E('div',{class:'e5sip-directory-table'},[E('table',{},[E('thead',{},E('tr',{},headings.map(function(h){return E('th',{},h);}))),E('tbody',{},value.entries.map(function(e){
   var actions=[],details;
    if(e.kind!=='internal'&&number(e.number))actions.push(self.dialLink(e.number));
    if(e.kind!=='internal'&&number(e.number))actions.push(sipui.button(_('Save contact'),function(){self.edit({number:e.number});}));
    actions.push(sipui.button(_('Delete'),function(){self.remove(e);},false,{disabled:!e.ended}));
    var direction=e.direction==='incoming'?_('Incoming'):e.direction==='outgoing'?_('Outgoing'):_('Internal call');
    details=[E('td',{},[E('strong',{},e.name||e.number||_('Anonymous')),e.name?E('small',{class:'e5sip-muted'},e.number):'',e.peer?E('small',{class:'e5sip-muted'},'→ '+e.peer):'']),E('td',{},[E('div',{class:'e5sip-message-meta'},[E('span',{},direction),e.kind==='internal'?'':E('span',{},slot(e.slot)),sipui.badge(outcome(e.result),e.result==='missed'?'warn':'')]),E('time',{class:'e5sip-muted'},new Date(e.started).toLocaleString())]),E('td',{},e.result==='interrupted'?'—':duration(e.seconds))];
   return E('tr',{},details.concat([E('td',{},E('div',{class:'e5sip-row-actions'},actions))]));
  }))])]):E('div',{class:'e5sip-empty'},contacts?_('No contacts found.'):_('No call records found.')));
 },
 render:function(){
  var self=this;this.mode=/\/history\/?$/.test(window.location.pathname||'')?'history':'contacts';this.generation=0;this.offset=0;this.disposed=false;
  this.feedback=E('div',{class:'e5sip-notice',role:'status',hidden:true});this.count=E('span',{class:'e5sip-muted'});this.rows=E('div',{});
  this.search=E('input',{type:'search',placeholder:_('Search name or phone number'),'aria-label':_('Search name or phone number')});
  this.search.addEventListener('keydown',function(e){if(e.key==='Enter'){self.offset=0;self.refresh();}});
  this.refreshButton=sipui.button(_('Refresh'),function(){self.refresh();});
  this.previous=sipui.button(_('Previous'),function(){self.offset=Math.max(0,self.offset-25);self.refresh();});this.next=sipui.button(_('Next'),function(){self.offset+=25;self.refresh();});
  var contacts=this.mode==='contacts',title=contacts?_('Contacts'):_('Call history');
  if(contacts)return this.contactsView();
  var root=E('div',{class:'e5sip e5sip-directory'},[sipui.stylesheet(),sipui.header(title,contacts?_('Save contacts on the device and choose a number for the web phone.'):_('Cellular and internal SIP calls, including missed calls. No audio is recorded here.'),[contacts?sipui.button(_('Add contact'),function(){self.edit();},true):sipui.button(_('Clear history'),function(){self.clear();})]),this.feedback,
   sipui.panel(title,contacts?_('Up to 500 contacts. Selecting a number does not start a call.'):_('Keeps the latest 2,000 records while the gateway is running. Service interruptions are marked separately.'),[E('div',{class:'e5sip-heading'},[this.count,E('div',{class:'e5sip-toolbar'},[this.search,sipui.button(_('Search'),function(){self.offset=0;self.refresh();}),this.refreshButton])]),this.rows,E('div',{class:'e5sip-pagination'},[this.previous,this.next])])]);
  window.addEventListener('pagehide',function(){self.disposed=true;self.generation++;},{once:true});this.refresh();return root;
 }
});
