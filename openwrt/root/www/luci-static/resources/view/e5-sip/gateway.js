'use strict';
'require view';
'require rpc';
'require ui';
'require poll';
'require dom';
'require e5-sip.ui as sipui';

var methods = {};
['status', 'config', 'addresses', 'yak_settings'].forEach(function(name) {
    methods[name] = rpc.declare({object:'e5-sip', method:name});
});
methods.save = rpc.declare({object:'e5-sip', method:'save', params:['enabled','listen','realm','advertise_ip','mute_e5_receiver','prefer_wideband']});
methods.account = rpc.declare({object:'e5-sip', method:'account', params:['username','password','enabled','incoming','sim']});
['delete', 'rotate', 'revoke', 'yak_test'].forEach(function(name) {
    methods[name] = rpc.declare({object:'e5-sip', method:name, params:['username']});
});
methods.service = rpc.declare({object:'e5-sip', method:'service', params:['action']});
methods.provision = rpc.declare({object:'e5-sip', method:'provision', params:['username','origin','companion']});
methods.yak_save = rpc.declare({object:'e5-sip', method:'yak_save', params:['username','enabled','token','remove','mode','url','api_key']});
methods.yak_qr = rpc.declare({object:'e5-sip', method:'yak_qr', params:['username','transport']});

var errors = {
    invalid_listen_address:_('Enter a LAN IPv4 address and port.'),
    listen_must_be_a_lan_ipv4_address:_('The SIP listener must use a LAN IPv4 address.'),
    invalid_sip_port:_('The SIP port must be between 1024 and 65535.'),
    invalid_advertise_address:_('Enter a valid LAN IPv4 address.'),
    invalid_realm:_('Use a domain-style SIP realm without spaces.'),
    invalid_or_duplicate_account:_('Use a unique account name with letters, digits, dots, hyphens or underscores.'),
    password_must_be_12_to_128_characters:_('The password must contain 12 to 128 characters.'),
    invalid_sim:_('Select slot 0 (IMEI1) or slot 1 (IMEI2).'), too_many_accounts:_('A maximum of 16 accounts is supported.'),
    config_unavailable:_('Gateway configuration is unavailable. Check the service installation.'),
    service_boot_sync_failed:_('Could not save startup registration. The previous settings were kept.'),
    service_action_failed:_('The service action failed. Check the listener address and system log.'),
    provisioning_unavailable:_('Binding is unavailable. Enable the gateway and account, then generate a new code.'),
    invalid_provisioning_origin:_('Open this page using the device LAN management address before generating a code.'),
    account_not_found:_('This account no longer exists. Refresh the account list.'),
    invalid_yak_token:_('Enter a valid YakPhone push token.'),
    yak_push_not_configured:_('Complete the credentials for the selected push mode.'),
    invalid_yak_mode:_('Select a Yak push mode.'),
    invalid_yak_server:_('Enter an HTTPS server origin or an HTTP loopback origin.'),
    invalid_yak_api_key:_('Enter a server API key of 32 to 256 characters without spaces.'),
    yak_push_failed:_('Could not reach the Yak push service.'),
    yak_push_rejected:_('The Yak push service rejected the notification.'),
    invalid_yak_transport:_('Select UDP or TCP.'),
    interface_discovery_failed:_('Device addresses are unavailable. Enter the listener address manually.')
};
var audioReasons = {
    mu300_audio_not_initialized:_('MU300 audio initialization has not completed.'),
    mu300_audio_bundle_missing:_('The MU300 audio driver package is missing.'),
    mu300_audio_asset_integrity_failed:_('A MU300 audio driver or DSP file failed its integrity check.'),
    mu300_audio_module_kernel_mismatch:_('The running kernel rejected the MU300 audio module format. Check that the APK matches the kernel.'),
    mu300_audio_module_symbols_missing:_('A MU300 audio module requires a kernel symbol or symbol version that is unavailable.'),
    mu300_audio_module_load_failed:_('The kernel could not load a MU300 audio module. Check the system log.'),
    mu300_audio_dsp_descriptor_mismatch:_('The MU300 DSP boot layout does not match the reserved memory.'),
    mu300_audio_dsp_start_failed:_('The MU300 audio DSP could not start. Check the system log.'),
    mu300_audio_dsp_unresponsive:_('The MU300 audio DSP did not answer the startup handshake.'),
    mu300_audio_pcm_busy:_('An audio stream is already using the MU300 sound card.'),
    mu300_audio_prepare_timeout:_('MU300 audio initialization timed out. Check the system log.'),
    mu300_audio_prepare_failed:_('MU300 audio initialization failed. Check the system log.'),
    mu300_audio_board_mismatch:_('This device does not match the MU300 audio backend.'),
    mu300_audio_memory_layout_missing:_('The device tree does not describe the required MU300 audio memory layout.'),
    mu300_audio_memory_not_reserved:_('MU300 audio needs memory reserved before Linux starts. Audio drivers have not been loaded.'),
    mu300_audio_firmware_missing:_('The MU300 audio DSP firmware has not been installed in the plugin.'),
    mu300_audio_driver_stack_missing:_('The MU300 audio driver stack is not ready.'),
    pro_audio_bundle_missing:_('The Pro audio driver package is missing.'),
    pro_audio_not_initialized:_('Pro audio initialization has not completed.'),
    pro_audio_module_kernel_mismatch:_('The supplied audio module does not match the running kernel. Install a module built for this kernel.'),
    pro_audio_module_invalid:_('An audio module is damaged or has an unsupported executable format.'),
    pro_audio_module_symbols_missing:_('The kernel rejected an audio module because a required symbol or symbol version is unavailable.'),
    pro_audio_module_load_failed:_('The kernel could not load an audio module. Check the kernel load error.'),
    pro_audio_running_kernel_unavailable:_('The running kernel information is unavailable.'),
    pro_audio_existing_dsp_unresponsive:_('The audio DSP has not answered its initialization handshake.'),
    pro_audio_existing_module_owner:_('Audio drivers are already owned by another instance. Restart the device before retrying.'),
    pro_audio_module_missing:_('A required Pro audio module is missing.'),
    media_profile_not_ready:_('No media profile has been installed.'),
    media_status_unavailable:_('Call audio status is unavailable.'),
    media_profile_board_mismatch:_('The media profile belongs to another board.'),
    alsa_tools_unavailable:_('The ALSA tools required for audio are missing.'),
    voice_pcm_endpoints_missing:_('The voice playback or capture endpoint is missing.')
};
function checked(result) {
    if (!result || result.error) throw new Error(errors[result && result.error] || _('The operation could not be completed.'));
    return result;
}
var showModal=sipui.modal;
var input=sipui.input;
var button=sipui.button;
var field=sipui.field;
var badge=sipui.badge;
function detail(label, value) {return E('div',{class:'e5sip-detail'},[E('dt',{},label),E('dd',{},value)]);}
var panel=sipui.panel;
function duration(seconds) {
    seconds=Math.max(0,Math.floor(seconds));
    return seconds>=60 ? String(Math.floor(seconds/60))+' '+_('min')+' '+String(seconds%60)+' '+_('sec') : String(seconds)+' '+_('sec');
}
function connection(cfg) {var port=String(cfg.listen || '').split(':').pop();return cfg.advertise_ip ? cfg.advertise_ip+':'+port : cfg.listen;}

return view.extend({
    handleSaveApply:null, handleSave:null, handleReset:null,
    load:function() {return Promise.all([methods.config().then(checked),methods.status().then(checked),methods.addresses().then(checked).catch(function(){return {addresses:[]};})]);},
    notify:function(message, error) {
        if(!this.feedback)return;
        this.feedback.hidden=false;this.feedback.classList.toggle('warn',!!error);
        dom.content(this.feedback,[E('span',{},message),button(_('Close'),L.bind(function(){this.feedback.hidden=true;},this))]);
    },
    copy:function(value) {
        var self=this;
        function fallback() {
            var node=E('textarea',{class:'e5sip-copy-buffer','aria-label':_('Copy value')},value);
            document.body.appendChild(node);node.select();var ok=false;
            try {ok=document.execCommand('copy');} catch(e) {}node.remove();
            if(!ok) throw new Error(_('Copy failed. Select and copy the value manually.'));
        }
        return Promise.resolve().then(function(){return window.navigator && window.navigator.clipboard ? window.navigator.clipboard.writeText(value).catch(fallback) : fallback();}).then(function(){self.notify(_('Copied.'));}).catch(function(err){self.notify(err.message,true);});
    },
    busy:function(title, action, restore) {
        if(this.working) return Promise.reject(new Error(_('An operation is already in progress.')));
        this.working=true;
        showModal(title,[E('div',{class:'e5sip-progress',role:'status'},[E('span',{class:'spinning'}),E('p',{},_('Please wait…'))])]);
        return Promise.resolve().then(action).then(checked).then(L.bind(function(result){this.working=false;ui.hideModal();return result;},this)).catch(L.bind(function(err){this.working=false;ui.hideModal();if(restore)restore(err);this.notify(err.message || _('Cannot communicate with the gateway.'),true);throw err;},this));
    },
    refresh:function() {
        return Promise.all([methods.config().then(checked),methods.status().then(checked)]).then(L.bind(function(data){
            this.cfg=data[0];
            if(!this.settingsDirty && this.settingsFields){var f=this.settingsFields;f.enabled.checked=this.cfg.enabled;f.listen.value=this.cfg.listen;f.realm.value=this.cfg.realm;f.advertise.value=this.cfg.advertise_ip || '';if(f.receiver)f.receiver.checked=this.cfg.mute_e5_receiver===true;f.wideband.checked=this.cfg.prefer_wideband===true;}
            this.update(data[1]);return data;
        },this)).catch(L.bind(function(err){this.showConnectionError(true);throw err;},this));
    },
    selectTab:function(name, account) {
        Object.keys(this.panes).forEach(L.bind(function(key){this.panes[key].hidden=key!==name;this.tabs[key].setAttribute('aria-selected',String(key===name));this.tabs[key].classList.toggle('active',key===name);},this));
        if(this.yakToken)this.yakToken.value='';
        if(this.yakKey)this.yakKey.value='';
        if(name==='yak')return this.refreshYak(account);
    },
    accountLabel:function(sim) {return sim===0 ? _('Slot 0 (IMEI1)') : sim===1 ? _('Slot 1 (IMEI2)') : _('Unknown slot');},
    showSecret:function(account, secret) {
        var node=input('password',secret,{readonly:true,autocomplete:'off','aria-label':_('New password')});
        showModal(_('Save your new password'),[E('div',{class:'e5sip-dialog'},[
            E('p',{},_('This password is shown only now. Existing clients must import a new binding code or update their password.')),
            field(_('Account'),E('code',{},account.username)),field(_('New password'),node),
            E('div',{class:'e5sip-actions'},[button(_('Show password'),function(){node.type=node.type==='password'?'text':'password';}),button(_('Copy password'),L.bind(function(){return this.copy(secret);},this))]),
            E('div',{class:'e5sip-dialog-footer'},[button(_('Close'),ui.hideModal),account.enabled ? button(_('Scan to bind'),L.bind(function(){return this.chooseBinding(account);},this),true) : ''])
        ])]);
    },
    editAccount:function(account) {
        var self=this, old=account || {}, suggested='client1', used=(this.cfg.accounts || []).map(function(a){return a.username;});
        for(var n=1;used.indexOf(suggested)>=0;n++)suggested='client'+String(n+1);
        var name=input('text',account ? old.username : suggested,{maxlength:32,disabled:!!account,autocomplete:'off'});
        var password=input('password','',{autocomplete:'new-password',maxlength:128});
        var enabled=input('checkbox');enabled.checked=account ? old.enabled : true;
        var incoming=input('checkbox');incoming.checked=account ? old.incoming : true;
        var sim=E('select',{},[0,1].map(function(i){return E('option',{value:i},self.accountLabel(i));}));sim.value=String(old.sim || 0);
        var content=E('div',{class:'e5sip-dialog'},[
            E('p',{class:'e5sip-muted'},_('One account uses one modem slot for calls and SMS. It does not change the data slot.')),
            E('div',{class:'e5sip-fields'},[field(_('Account'),name),field(_('Password'),password,account ? _('Leave blank to keep the current password.') : _('Leave blank to generate a random password.')),
                field(_('Slot for calls and SMS'),sim,_('Slot 0 uses IMEI1; slot 1 uses IMEI2.')),field(_('Enabled'),enabled),field(_('Receive calls and SMS from this slot'),incoming)]),
            E('div',{class:'e5sip-dialog-footer'},[button(_('Cancel'),ui.hideModal),button(_('Save'),function(){
                if(!/^[A-Za-z0-9][A-Za-z0-9_.-]{0,31}$/.test(name.value.trim())){show(new Error(errors.invalid_or_duplicate_account));return;}
                if(password.value && (password.value.length<12 || password.value.length>128)){show(new Error(errors.password_must_be_12_to_128_characters));return;}
                self.busy(_('Saving account…'),function(){return methods.account(name.value.trim(),password.value,enabled.checked,incoming.checked,Number(sim.value));},show).then(function(result){
                    if(result.password)self.showSecret({username:name.value.trim(),enabled:enabled.checked,sim:Number(sim.value)},result.password);
                    else self.notify(_('Account saved. Active registrations are updated automatically.'));
                    return self.refresh();
                }).catch(function(){});
            },true)])
        ]);
        function show(err){showModal(account ? _('Edit account') : _('Add account'),[err ? E('p',{class:'e5sip-notice warn',role:'alert'},err.message) : '',content]);}show();
    },
    confirmAccount:function(account, action) {
        var self=this, deleting=action==='delete', rotating=action==='rotate';
        var title=deleting ? _('Delete account') : rotating ? _('Reset password') : _('Unbind client');
        var message=deleting ? _('Delete this SIP account? Its saved credentials will be removed.') : rotating ? _('Generate a new random password? The old password and binding code will stop working. Active calls from this account may end.') : _('Disable this account and disconnect its client? An active gateway call will end. Enable the account again before reconnecting.');
        showModal(title,[E('div',{class:'e5sip-dialog'},[E('p',{},message),E('code',{},account.username),E('div',{class:'e5sip-dialog-footer'},[
            button(_('Cancel'),ui.hideModal),button(title,function(){self.busy(title,function(){return action==='unbind' ? methods.account(account.username,'',false,account.incoming,account.sim) : methods[action](account.username);}).then(function(result){if(rotating)self.showSecret(account,result.password);return self.refresh();}).catch(function(){});},true)
        ])])]);
    },
    deleteAccount:function(account){this.confirmAccount(account,'delete');},
    unbindAccount:function(account){this.confirmAccount(account,'unbind');},
    enableAccount:function(account) {this.busy(_('Enabling account…'),function(){return methods.account(account.username,'',true,account.incoming,account.sim);}).then(L.bind(this.refresh,this)).catch(function(){});},
    bindingAccount:function(account,details) {
        return E('section',{class:'e5sip-bind-accounts'},[
            E('div',{class:'e5sip-bind-account-title'},[E('strong',{},account.username),badge(this.accountLabel(account.sim))]),
            details
        ]);
    },
    bindingGuide:function(steps) {
        return E('div',{class:'e5sip-bind-guide'},[
            E('h3',{},_('Scan to bind')),
            E('ol',{},steps.map(function(step){return E('li',{},step);}))
        ]);
    },
    chooseBinding:function(account) {
        var self=this;
        function choice(name,description,action) {
            var id='e5sip-choice-'+name;
            return button([
                E('span',{class:'e5sip-client-choice-copy'},[
                    E('strong',{},name),E('span',{id:id,class:'e5sip-muted'},description)
                ]),
                E('span',{class:'e5sip-client-choice-arrow','aria-hidden':'true'})
            ],action,false,{class:'cbi-button e5sip-client-choice','aria-label':name,'aria-describedby':id});
        }
        var dialog=showModal(_('Scan to bind'),[E('div',{class:'e5sip-bind e5sip-client-picker'},[
            this.bindingAccount(account,E('code',{},connection(this.cfg))),
            E('div',{class:'e5sip-client-choices'},[
                choice('Linphone',_('Import by QR code or provisioning link.'),function(){return self.bindAccount(account);}),
                choice('YakPhone',_('Scan a QR code in the SIP account screen.'),function(){return self.bindYak(account);})
            ]),
            E('div',{class:'e5sip-dialog-footer e5sip-picker-footer'},[button(_('Close'),ui.hideModal)])
        ])]);
        if(dialog)dialog.classList.toggle('e5sip-picker-modal',true);
    },
    bindYak:function(account) {
        var self=this;
        var transport=E('select',{},['UDP','TCP'].map(function(name){return E('option',{value:name},name);}));
        transport.value='UDP';
        var output=E('div',{class:'e5sip-yak-code'});
        var feedback=E('p',{class:'e5sip-muted',role:'status'});
        var generateButton=button(_('Generate again'),generate);
        var timeout;
        function hideCode(message) {
            clearTimeout(timeout);
            dom.content(output,E('div',{class:'e5sip-qr-placeholder','aria-hidden':'true'},_('QR code')));
            dom.content(feedback,E('span',{},message || ''));
        }
        function close() {
            hideCode();
            ui.hideModal();
        }
        transport.addEventListener('change',generate);
        function show() {
            var dialog=showModal(_('Connect YakPhone'),[E('div',{class:'e5sip-bind'},[
                self.bindingAccount(account,E('code',{},connection(self.cfg))),
                E('div',{class:'e5sip-bind-main'},[
                    E('div',{class:'e5sip-qr-column'},[output,E('div',{class:'e5sip-qr-meta'},[feedback])]),
                    self.bindingGuide([
                        _('Connect the phone to this device Wi-Fi or the same LAN.'),
                        _('In YakPhone, open the QR scanner from the SIP account screen.'),
                        _('Import this configuration and wait for the account to register.')
                    ])
                ]),
                E('div',{class:'e5sip-yak-controls'},[
                    E('small',{class:'e5sip-muted'},_('This QR code contains your SIP password. Keep it private.')),
                    field(_('Transport'),transport)
                ]),
                E('div',{class:'e5sip-dialog-footer e5sip-yak-footer'},[
                    button(_('Yak push'),function(){close();return self.selectTab('yak',account.username);}),
                    generateButton,
                    button(_('Close'),close,true)
                ])
            ])]);
            if(dialog)dialog.classList.toggle('e5sip-bind-modal',true);
        }
        function generate() {
            hideCode();
            return self.busy(_('Generating binding code…'),function(){
                return methods.yak_qr(account.username,transport.value);
            },function(err){
                hideCode(err.message);
                show();
            }).then(function(result){
                dom.content(output,E('img',{src:result.png,alt:_('YakPhone account QR code'),class:'e5sip-qr e5sip-yak-qr',width:320,height:320}));
                dom.content(feedback,E('span',{},_('Hidden after 90 seconds')));
                show();
                timeout=setTimeout(function(){
                    hideCode(_('The QR code is hidden. Generate it again to scan.'));
                },90000);
            }).catch(function(){});
        }
        return generate();
    },
    manualAccount:function(account) {
        var self=this, server=connection(this.cfg);
        function line(label,value){return field(label,E('div',{class:'e5sip-copy-row'},[input('text',value,{readonly:true}),button(_('Copy'),function(){return self.copy(value);})]));}
        showModal(_('Manual connection'),[E('div',{class:'e5sip-dialog'},[
            E('p',{},_('Use these values when adding a third-party SIP account. The saved password is never returned by this page.')),
            line(_('Account'),account.username),line(_('Server / outbound proxy'),server),line(_('SIP address'),'sip:'+account.username+'@'+server),line(_('SIP realm'),this.cfg.realm),
            E('p',{class:'e5sip-muted'},_('UDP or TCP · Media encryption optional. Always use this gateway as the outbound proxy.')),
            E('div',{class:'e5sip-dialog-footer'},[
                button(_('Close'),ui.hideModal),
                account.enabled ? button(_('Scan to bind'),function(){return self.chooseBinding(account);},true) : null
            ].filter(Boolean))
        ])]);
    },
    bindAccount:function(account,companion,downloadOrigin) {
        var self=this,explicitOrigin=!!downloadOrigin;companion=companion||'';downloadOrigin=downloadOrigin||window.location.origin;
        function httpOrigin(code){try{var candidate=new URL(code.http_origin);if(candidate.protocol==='http:'&&candidate.hostname===new URL(window.location.origin).hostname&&!candidate.username&&!candidate.password)return candidate.origin;}catch(e){}return '';}
        var others=(this.cfg.accounts||[]).filter(function(a){return a.enabled&&a.sim!==account.sim;});
        return this.busy(_('Generating binding code…'),function(){return methods.provision(account.username,downloadOrigin,companion).then(function(code){
            var preferred=httpOrigin(code);
            if(!explicitOrigin&&downloadOrigin.indexOf('https:')===0&&preferred){downloadOrigin=preferred;return methods.provision(account.username,downloadOrigin,companion);}
            return code;
        });}).then(function(code){
            var link=input('text',code.url,{readonly:true,'aria-label':_('Provisioning link')});
            var paired=E('select',{'aria-label':_('Also bind another slot')},[E('option',{value:''},_('Only this account'))].concat(others.map(function(a){return E('option',{value:a.username},self.accountLabel(a.sim)+' · '+a.username);})));paired.value=companion;
            paired.addEventListener('change',function(){return self.bindAccount(account,paired.value,downloadOrigin);});
            var origins=[window.location.origin];
            var fallback=httpOrigin(code);if(fallback&&fallback!==origins[0])origins.push(fallback);
            var transport=E('select',{'aria-label':_('Download transport'),title:_('Download transport')},origins.map(function(origin){return E('option',{value:origin},origin.indexOf('https:')===0?_('HTTPS (encrypted)'):_('HTTP (trusted LAN)'));}));transport.value=downloadOrigin;
            transport.addEventListener('change',function(){return self.bindAccount(account,companion,transport.value);});
            self.binding={expires:Date.parse(code.expires),note:E('p',{class:'e5sip-muted',role:'status'})};self.updateBinding();
            var dialog=showModal(_('Bind Linphone'),[E('div',{class:'e5sip-bind'},[
                self.bindingAccount(account,others.length?field(_('Also bind another slot'),paired,_('Choose both accounts, then scan this code once to register both slots.')):E('p',{class:'e5sip-muted'},_('Create an enabled account for the other slot to bind both slots.'))),
                E('div',{class:'e5sip-bind-main'},[
                    E('div',{class:'e5sip-qr-column'},[E('img',{class:'e5sip-qr',src:code.png,alt:_('Linphone binding QR code'),width:320,height:320}),E('div',{class:'e5sip-qr-meta'},[self.binding.note,E('a',{class:'e5sip-qr-save',href:code.png,download:'linphone-binding.png'},_('Save QR image'))])]),
                    self.bindingGuide([
                        _('Connect the phone to this device Wi-Fi or the same LAN.'),
                        _('In Linphone, open the QR scanner or Provisioning Link.'),
                        _('Import this configuration and wait for the account to register.')
                    ])
                ]),
                E('div',{class:'e5sip-bind-link'},[E('div',{class:'e5sip-bind-link-title'},[E('label',{class:'e5sip-label',for:'e5sip-provision-link'},_('Provisioning link')),origins.length>1?transport:'']),E('div',{class:'e5sip-copy-row'},[link,button(_('Copy link'),function(){return self.copy(code.url);})]),E('small',{class:'e5sip-muted'},downloadOrigin.indexOf('http:')===0?_('HTTP sends account credentials without encryption. Use only on a trusted LAN.'):origins.length>1?_('If Linphone rejects the device certificate, select HTTP on a trusted LAN.'):_('On the same phone, copy this link into Linphone Provisioning Link.'))]),
                E('details',{class:'e5sip-bind-details'},[E('summary',{},_('Binding details')),E('p',{},_('This code grants calls and SMS access to the selected accounts. Importing remote configuration can replace existing Linphone accounts and credentials. Share it only with the intended client.')),E('p',{},_('Generating another code invalidates this one. Closing this window does not revoke it.'))])
            ]),E('div',{class:'e5sip-dialog-footer e5sip-bind-footer'},[
                button(_('Revoke code'),function(){self.busy(_('Revoking binding code…'),function(){return methods.revoke(account.username);}).then(function(){self.binding=null;self.notify(_('Binding code revoked. Already imported clients remain registered.'));}).catch(function(){});}),
                button(_('Generate again'),function(){self.binding=null;return self.bindAccount(account,companion,downloadOrigin);}),button(_('Close'),function(){self.binding=null;ui.hideModal();},true)
            ])]);
            link.id='e5sip-provision-link';if(dialog)dialog.classList.toggle('e5sip-bind-modal',true);
        }).catch(function(){});
    },
    updateBinding:function() {
        if(!this.binding)return;var left=Math.ceil((this.binding.expires-this.deviceNow())/1000);
        dom.content(this.binding.note,left>0 ? [_('Code expires in'),': ',duration(left)] : _('Code expired. Generate a new code before importing.'));
    },
    deviceNow:function() {
        return this.deviceClock ? this.deviceClock.time+performance.now()-this.deviceClock.received : Date.now();
    },
    serviceAction:function(action) {
        var self=this;
        function execute(){return self.busy(_('Updating service…'),function(){return methods.service(action);}).then(function(){self.restartRequired=false;return self.refresh();}).catch(function(){});}
        if(action==='start')return execute();
        showModal(action==='restart' ? _('Restart gateway') : _('Stop gateway'),[E('div',{class:'e5sip-dialog'},[
            E('p',{},this.status && this.status.bridge ? _('There is an active gateway call. This action will end it and temporarily disconnect clients.') : _('Clients will temporarily disconnect. Starting or restarting the service does not change the modem or selected slot.')),
            E('div',{class:'e5sip-dialog-footer'},[button(_('Cancel'),ui.hideModal),button(_('Continue'),execute,true)])
        ])]);
    },
    updateAccounts:function(status) {
        var self=this, bindings={};(status.registrations || []).forEach(function(r){bindings[r.username]=r;});
        var query=(this.accountSearch.value || '').toLowerCase(), filter=this.accountFilter.value;
        var accounts=(this.cfg.accounts || []).filter(function(a){var online=status.running && bindings[a.username];return a.username.toLowerCase().indexOf(query)>=0 && (filter==='all' || (filter==='online' && online && a.enabled) || (filter==='offline' && a.enabled && !online) || (filter==='disabled' && !a.enabled));});
        var rows=accounts.map(function(a){
            var r=status.running && bindings[a.username];
            return E('article',{class:'e5sip-account'},[
                E('div',{class:'e5sip-heading'},[E('div',{},[E('h4',{},a.username),E('small',{class:'e5sip-muted'},self.accountLabel(a.sim))]),badge(!a.enabled ? _('Disabled') : r ? _('Registered') : _('Not registered'),!a.enabled ? '' : r ? 'good':'warn')]),
                E('dl',{class:'e5sip-details'},[detail(_('Client'),r ? String(r.transport).toUpperCase()+' · '+r.endpoint : '—'),detail(_('Registration expires in'),r ? duration((Date.parse(r.expires)-self.deviceNow())/1000) : '—'),detail(_('Incoming calls and SMS'),a.incoming ? _('Enabled') : _('Disabled')),detail(_('SIP address'),'sip:'+a.username+'@'+connection(self.cfg))]),
                E('div',{class:'e5sip-row-actions'},[a.enabled ? button(_('Scan to bind'),function(){return self.chooseBinding(a);},true,{disabled:!self.cfg.enabled}) : button(_('Enable'),function(){self.enableAccount(a);},true),button(_('Connection details'),function(){self.manualAccount(a);}),button(_('Edit'),function(){self.editAccount(a);})]),
                E('details',{class:'e5sip-account-more'},[E('summary',{},_('More actions')),E('div',{class:'e5sip-row-actions'},[button(_('Copy SIP address'),function(){return self.copy('sip:'+a.username+'@'+connection(self.cfg));}),a.enabled ? button(_('Unbind'),function(){self.unbindAccount(a);}) : '',button(_('Reset password'),function(){self.confirmAccount(a,'rotate');}),button(_('Delete'),function(){self.deleteAccount(a);})])])
            ]);
        });
        dom.content(this.accounts,rows.length ? rows : E('div',{class:'e5sip-empty'},[E('strong',{},(this.cfg.accounts || []).length ? _('No matching accounts.') : _('Connect your first client')),E('p',{},(this.cfg.accounts || []).length ? _('Try another search or status filter.') : _('Create an account, choose its slot, then scan the Linphone binding code.')),!(this.cfg.accounts || []).length ? button(_('Add account'),function(){self.editAccount();},true) : '']));
    },
    update:function(status) {
        this.status=status;this.backend=status.backend;if(!this.cards)return;
        var deviceTime=Date.parse(status.server_time);
        if(Number.isFinite(deviceTime))this.deviceClock={time:deviceTime,received:performance.now()};
        this.updateBinding();this.showConnectionError(false);
        var active=(this.cfg.accounts || []).filter(function(a){return a.enabled;}).length;
        var online=status.running ? (status.registrations || []).length : 0;
        dom.content(this.heroStatus,[badge(status.running ? _('Running') : _('Stopped'),status.running ? 'good':'warn')]);
        var reason=String(status.audio_reason || ''), reasonCode=reason.split(/\n|: /,1)[0];
        var audioDetail=status.audio_ready ? _('Device media profile is enabled.') : (audioReasons[reasonCode] || reason || _('Call audio status is unavailable.'));
        dom.content(this.cards,[panel(_('Service'),null,[E('strong',{},status.running ? _('Running') : _('Stopped')),E('small',{},status.listen || this.cfg.listen)]),panel(_('Registered clients'),null,[E('strong',{},String(online)+' / '+String(active)),E('small',{},_('Online / enabled accounts'))]),panel(_('Cellular voice'),null,[E('strong',{},status.voice_ready ? _('Ready') : _('Unavailable')),E('small',{},_('Uses the existing modem service'))]),panel(_('Call audio'),null,[E('strong',{},status.audio_ready ? _('Ready') : _('Not ready')),E('small',{},audioDetail)])]);
        var bridge=status.bridge, sms=status.sms || {};
        dom.content(this.activity,[E('div',{class:'e5sip-heading'},[E('h3',{},_('Current call')),badge(bridge ? (bridge.active ? _('Connected') : _('Connecting…')) : _('Idle'),bridge?'good':'')]),bridge ? E('dl',{class:'e5sip-details'},[detail(_('Direction'),bridge.incoming ? _('Incoming call') : _('Outgoing call')),detail(_('Account'),bridge.account),detail(_('Slot'),this.accountLabel(bridge.sim)),bridge.capture_rate ? detail(_('Capture sample rate'),(bridge.capture_rate / 1000)+' kHz') : null].filter(Boolean)) : E('div',{class:'e5sip-empty e5sip-empty-compact'},[E('strong',{},_('No active gateway call.')),E('p',{},_('Use Linphone to dial or answer. The account determines which slot is used.'))])]);
        dom.content(this.sms,[E('h3',{},_('SMS activity')),E('p',{class:'e5sip-muted'},_('Counters since service start; they are not carrier delivery receipts.')),E('div',{class:'e5sip-sms-stats'},[[_('Submitted'),sms.submitted],[_('Failed or uncertain'),sms.failed],[_('Sending'),sms.sending],[_('Waiting for client'),sms.queued_incoming]].map(function(item){return E('div',{},[E('strong',{},String(item[1] || 0)),E('span',{},item[0])]);})),sms.last_error ? E('p',{class:'e5sip-notice warn'},_('SMS submission failed or its result is unknown. Do not resend automatically; check the device SMS panel.')) : '',sms.queue_error ? E('p',{class:'e5sip-notice warn'},_('The incoming SMS queue could not be saved. Check free storage before continuing.')) : '']);
        var ready=!!(this.cfg.enabled && status.running && status.voice_ready && status.audio_ready && active && online);
        dom.content(this.setup,[E('h3',{},ready ? _('Gateway ready') : _('Finish setup')),E('ol',{class:'e5sip-checklist'},[[this.cfg.enabled && status.running,_('Enable and start the gateway')],[active>0,_('Create an enabled SIP account')],[online>0,_('Import the binding code in Linphone')],[status.voice_ready && status.audio_ready,_('Cellular voice and audio are ready')]].map(function(step){return E('li',{class:step[0]?'complete':''},[E('span',{'aria-hidden':'true'},step[0]?'✓':'·'),step[1]]);})),E('div',{class:'e5sip-actions'},[button(active ? _('Manage clients') : _('Add account'),L.bind(function(){if(active)this.selectTab('clients');else this.editAccount();},this),true),button(_('Connection help'),L.bind(function(){this.selectTab('help');},this))])]);
        this.restartRequired=!!(status.running && (this.cfg.listen!==status.listen || this.cfg.realm!==status.realm || (this.cfg.advertise_ip || '')!==(status.advertise_ip || '') || !this.cfg.enabled)) || this.restartRequired;
        if((status.internal_calls||[]).length)this.activity.appendChild(E('div',{class:'e5sip-internal-calls'},[E('h4',{},_('Internal calls'))].concat(status.internal_calls.map(function(c){return E('div',{class:'e5sip-heading'},[E('span',{},c.caller+' → '+c.callee),badge(c.active?_('Connected'):_('Connecting…'),c.active?'good':'')]);}))));
        this.updateSettingsHint();this.updateAccounts(status);
    },
    showConnectionError:function(show) {if(this.connectionError)this.connectionError.hidden=!show;},
    updateSettingsHint:function() {dom.content(this.settingsHint,this.settingsDirty ? _('Unsaved changes. Status refreshes will not overwrite your inputs.') : this.restartRequired ? _('Settings saved. Restart the gateway to apply changes.') : _('Account changes apply automatically. Listener changes require a gateway restart.'));},
    saveSettings:function(restart) {
        var self=this;
        if(restart && this.status && this.status.bridge){showModal(_('Restart gateway'),[E('p',{},_('There is an active gateway call. This action will end it and temporarily disconnect clients.')),E('div',{class:'e5sip-dialog-footer'},[button(_('Cancel'),ui.hideModal),button(_('Save and restart'),function(){self.commitSettings(true);},true)])]);return;}
        return this.commitSettings(restart);
    },
    commitSettings:function(restart) {
        var self=this,f=this.settingsFields;
        return this.busy(_('Saving settings…'),function(){
            var args=[f.enabled.checked,f.listen.value.trim(),f.realm.value.trim(),f.advertise.value.trim()];
            args.push(f.receiver ? f.receiver.checked : false,f.wideband.checked);
            return methods.save.apply(null,args);
        }).then(function(result){
            self.settingsDirty=false;self.restartRequired=self.restartRequired || result.restart_required!==false;
            if(!restart)return self.refresh().then(function(){self.notify(self.restartRequired ? _('Settings saved. Restart the gateway to apply changes.') : _('Settings saved.'));});
            return self.busy(_('Updating service…'),function(){return methods.service(f.enabled.checked ? 'restart':'stop');}).then(function(){self.restartRequired=false;return self.refresh();});
        }).catch(function(){});
    },
    refreshYak:function(username) {
        var self=this;
        var request=methods.yak_settings().then(checked);
        this.yakRequest=request;
        this.yakToken=null;
        this.yakKey=null;
        dom.content(this.yakSettings,E('p',{role:'status'},_('Please wait…')));
        return request.then(function(result){
            if(self.yakRequest===request)self.renderYak(result.accounts,username);
        }).catch(function(){
            if(self.yakRequest===request)dom.content(self.yakSettings,[
                E('p',{role:'alert'},_('Cannot load Yak push settings.')),
                button(_('Retry'),function(){return self.refreshYak(username);})
            ]);
        });
    },
    renderYak:function(accounts,username) {
        var self=this;
        if(!accounts.length) {
            dom.content(this.yakSettings,E('p',{},_('Create a SIP account under Clients first.')));
            return;
        }
        var selected=accounts.find(function(account){return account.username===username;}) || accounts[0];
        var select=E('select',{change:function(){self.renderYak(accounts,select.value);}},accounts.map(function(account){
            return E('option',{value:account.username},account.username+' · '+self.accountLabel(account.slot));
        }));
        select.value=selected.username;
        var enabled=input('checkbox');
        enabled.checked=selected.enabled===true;
        var token=input('password','',{autocomplete:'off',maxlength:514});
        var address=input('text',selected.url || '',{placeholder:'http://127.0.0.1:8787',maxlength:2048});
        var key=input('password','',{autocomplete:'off',maxlength:256});
        this.yakToken=token;
        this.yakKey=key;
        var tokenField=field(_('YakPhone push token'),token,selected.token_set ? _('A token is saved. Leave this field empty to keep it.') : _('Paste the push token from YakPhone.'));
        var addressField=field(_('Self-hosted server address'),address,_('Use HTTPS for a remote server. HTTP is available for loopback addresses.'));
        var keyField=field(_('Self-hosted API key'),key,selected.key_set ? _('Leave blank to keep the saved key at this address. Enter a new key if the address changes.') : _('Enter the API key from your YakPhone push server.'));
        var guide=E('p',{},E('a',{href:'https://github.com/HaoQiUK/yakphone-push/blob/e03d45d7d6c02a68369a6b572f7c9845497ac836/README.zh-CN.md',target:'_blank',rel:'noopener noreferrer'},_('Self-hosted YakPhone setup guide')));
        var mode=E('select',{change:updateMode},[
            E('option',{value:'hosted'},_('Yak hosted')),
            E('option',{value:'self_hosted'},_('Self-hosted')),
            E('option',{value:'fallback'},_('Self-hosted with Yak fallback'))
        ]);
        mode.value=selected.mode || 'hosted';
        function updateMode() {
            tokenField.hidden=mode.value==='self_hosted';
            addressField.hidden=keyField.hidden=guide.hidden=mode.value==='hosted';
        }
        updateMode();
        function save(remove) {
            var value=remove ? '' : token.value.trim();
            var apiKey=remove ? '' : key.value.trim();
            token.value='';
            key.value='';
            return self.busy(_('Please wait…'),function(){
                return methods.yak_save(selected.username,!remove && enabled.checked,value,remove,mode.value,address.value.trim(),apiKey);
            }).then(function(){
                self.notify(_('Settings saved.'));
                return self.refreshYak(selected.username);
            }).catch(function(){});
        }
        function test() {
            showModal(_('Send test push'),[E('div',{class:'e5sip-dialog'},[
                E('p',{},_('Send a test incoming-call notification using the saved push settings?')),
                E('div',{class:'e5sip-dialog-footer'},[
                    button(_('Cancel'),ui.hideModal),
                    button(_('Send test push'),function(){
                        return self.busy(_('Please wait…'),function(){return methods.yak_test(selected.username);}).then(function(result){
                            self.notify(result.provider==='self_hosted' ?
                                _('The self-hosted service accepted the test notification.') :
                                _('The Yak service accepted the test notification.'));
                        }).catch(function(){});
                    },true)
                ])
            ])]);
        }
        dom.content(this.yakSettings,[
            E('div',{class:'e5sip-fields'},[
                field(_('Account'),select),
                field(_('Enable incoming-call push'),enabled),
                field(_('Push mode'),mode),
                tokenField,addressField,keyField
            ]),
            guide,
            selected.incoming ? null : E('p',{class:'e5sip-notice'},_('Enable this SIP account and allow incoming calls for automatic push.')),
            E('div',{class:'e5sip-actions'},[
                button(_('Save'),function(){return save(false);},true),
                button(_('Clear push settings'),function(){return save(true);},false,{disabled:!selected.token_set && !selected.url}),
                button(_('Send test push'),test,false,{disabled:!selected.ready})
            ])
        ]);
    },
    render:function(data) {
        var self=this;this.cfg=data[0];this.backend=data[1].backend;this.working=false;this.settingsDirty=false;this.restartRequired=false;
        this.cards=E('div',{class:'e5sip-stats'});this.accounts=E('div',{class:'e5sip-account-grid'});this.activity=E('section',{class:'e5sip-panel'});this.sms=E('section',{class:'e5sip-panel'});this.setup=E('section',{class:'e5sip-panel'});this.heroStatus=E('div',{class:'e5sip-header-status'});
        this.feedback=E('div',{class:'e5sip-notice',role:'status',hidden:true});
        this.connectionError=E('div',{class:'e5sip-notice warn',role:'status',hidden:true},[_('Cannot refresh gateway status. The values below are from the last successful update.'),button(_('Retry'),function(){self.refresh().catch(function(){self.showConnectionError(true);});})]);
        this.accountSearch=input('search','',{placeholder:_('Search accounts'),'aria-label':_('Search accounts'),input:function(){self.updateAccounts(self.status);}});
        this.accountFilter=E('select',{'aria-label':_('Filter accounts'),change:function(){self.updateAccounts(self.status);}},[['all',_('All accounts')],['online',_('Registered')],['offline',_('Not registered')],['disabled',_('Disabled')]].map(function(item){return E('option',{value:item[0]},item[1]);}));this.accountFilter.value='all';
        this.settingsHint=E('p',{class:'e5sip-notice',role:'status'});
        var enabled=input('checkbox');enabled.checked=this.cfg.enabled;
        var listen=input('text',this.cfg.listen,{placeholder:'192.168.9.1:5060'}),realm=input('text',this.cfg.realm),advertise=input('text',this.cfg.advertise_ip,{placeholder:_('Same as the listener address')});
        var receiver=data[1].e5_receiver_mute_supported===true ? input('checkbox') : null;
        if(receiver)receiver.checked=this.cfg.mute_e5_receiver===true;
        var wideband=input('checkbox');wideband.checked=this.cfg.prefer_wideband===true;
        this.settingsFields={wideband:wideband,enabled:enabled,listen:listen,realm:realm,advertise:advertise,receiver:receiver};
        [enabled,listen,realm,advertise,receiver,wideband].filter(Boolean).forEach(function(node){node.addEventListener('input',function(){self.settingsDirty=true;self.updateSettingsHint();});node.addEventListener('change',function(){self.settingsDirty=true;self.updateSettingsHint();});});
        var addresses=E('select',{'aria-label':_('Use a device address'),change:function(){if(this.value){var port=listen.value.split(':').pop();listen.value=this.value+':'+(/^\d+$/.test(port)?port:'5060');self.settingsDirty=true;self.updateSettingsHint();}this.value='';}},[E('option',{value:''},_('Use a device address'))].concat((data[2].addresses || []).map(function(item){return E('option',{value:item.address},item.interface+' · '+item.address);})));addresses.value='';
        this.yakSettings=E('div');
        this.panes={
            overview:E('div',{class:'e5sip-pane'},[this.cards,E('div',{class:'e5sip-overview-grid'},[this.activity,this.sms]),this.setup]),
            clients:E('div',{class:'e5sip-pane',hidden:true},[panel(_('SIP accounts'),_('Registered accounts can call each other using their SIP addresses. Phone numbers still use the selected cellular slot. Internal audio is direct between LAN clients and is not included in cellular call recordings.'),[E('div',{class:'e5sip-toolbar'},[this.accountSearch,this.accountFilter,button(_('Add account'),function(){self.editAccount();},true)]),this.accounts])]),
            settings:E('div',{class:'e5sip-pane',hidden:true},[panel(_('Service settings'),_('Choose an address reachable by your Linphone clients.'),[
                this.settingsHint,E('div',{class:'e5sip-fields'},[field(_('Enable SIP gateway'),enabled,_('Start the gateway automatically with the device.')),receiver ? field(_('Mute the E5 earpiece during SIP calls'),receiver,_('Mute the local earpiece during an active bridged call on the handset route. Off by default.')) : null,field(_('Listener address'),listen,_('IPv4 address and SIP port on this device.')),field(_('Device addresses'),addresses,_('Select a reachable LAN interface. Cellular and tunnel addresses may not be reachable from your phone.'))].filter(Boolean)),
                E('details',{class:'e5sip-advanced'},[E('summary',{},_('Advanced connection settings')),E('div',{class:'e5sip-fields'},[field(_('SIP realm'),realm,_('Authentication domain; clients should connect to the listener address.')),field(_('Advertised address'),advertise,_('Only override this when the client must use a different reachable address.'))])]),
                E('div',{class:'e5sip-fields'},[field(_('Prefer HD calls'),wideband,_('Prefer 16 kHz call audio when supported. Falls back to 8 kHz automatically.'))]),
                E('div',{class:'e5sip-actions'},[button(_('Save'),function(){self.saveSettings(false);}),button(_('Save and restart'),function(){self.saveSettings(true);},true)])
            ]),panel(_('Service controls'),_('Stopping the service disconnects SIP clients but does not disable cellular networking.'),[E('div',{class:'e5sip-actions'},[button(_('Start'),function(){self.serviceAction('start');}),button(_('Restart'),function(){self.serviceAction('restart');}),button(_('Stop'),function(){self.serviceAction('stop');})])])]),
            yak:E('div',{class:'e5sip-pane',hidden:true},[panel(_('Yak push'),null,[this.yakSettings])]),
            help:E('div',{class:'e5sip-pane',hidden:true},[panel(_('Connect Linphone'),_('Scan a binding code for the simplest setup.'),[
                E('ol',{class:'e5sip-guide'},[E('li',{},_('Connect the phone to this device Wi-Fi or the same LAN.')),E('li',{},_('Add an account under Clients and choose slot 0 (IMEI1) or slot 1 (IMEI2).')),E('li',{},_('Choose Scan to bind. On the same phone, copy the provisioning link into Linphone.')),E('li',{},_('Wait for Registered, then dial a phone number or send a plain-text message in Linphone.'))]),E('div',{class:'e5sip-actions'},[button(_('Manage clients'),function(){self.selectTab('clients');},true)])
            ]),panel(_('Common questions'),null,[
                E('details',{},[E('summary',{},_('Registered, but calls or SMS do not work?')),E('p',{},_('Regenerate the binding code and import it again. Old outbound proxy or codec settings may remain from another account. For manual setup, set the gateway address as the outbound proxy and enable PCMU.'))]),
                E('details',{},[E('summary',{},_('Which slot will be used?')),E('p',{},_('Accounts use slot 0 (IMEI1) or slot 1 (IMEI2). The plugin does not select physical card sources or change the data slot.'))]),
                E('details',{},[E('summary',{},_('What does SMS accepted mean?')),E('p',{},_('Accepted means queued by this gateway, not delivered by the carrier. Check the device SMS panel if submission fails.'))]),
                E('details',{},[E('summary',{},_('Does closing or revoking a QR code disconnect clients?')),E('p',{},_('No. Codes expire after five minutes, but imported credentials remain valid. Unbind the account or reset its password to remove client access.'))]),
                E('details',{},[E('summary',{},_('Can this be exposed to the Internet?')),E('p',{},_('Use SIP on a trusted LAN. The web phone uses HTTPS and encrypted WebRTC audio; public-network traversal is not configured.'))])
            ])])
        };
        this.tabs={};var nav=E('nav',{class:'e5sip-tabs',role:'tablist','aria-label':_('Gateway sections')});
        [['overview',_('Overview')],['clients',_('Clients')],['settings',_('Settings')],['yak',_('Yak push')],['help',_('Help')]].forEach(function(item){
            var tab=button(item[1],function(){self.selectTab(item[0]);},false,{role:'tab','aria-selected':String(item[0]==='overview'),'aria-controls':'e5sip-'+item[0]});tab.id='e5sip-tab-'+item[0];self.tabs[item[0]]=tab;nav.appendChild(tab);
            self.panes[item[0]].id='e5sip-'+item[0];self.panes[item[0]].setAttribute('role','tabpanel');self.panes[item[0]].setAttribute('aria-labelledby',tab.id);
        });
        var root=E('div',{class:'e5sip e5sip-gateway'},[
            sipui.stylesheet(),
            sipui.header(_('SIP gateway'),_('Your device slots, connected to Linphone.'),[this.heroStatus,button(_('Refresh'),function(){self.refresh().catch(function(){self.showConnectionError(true);});})]),
            this.feedback,this.connectionError,
            E('div',{class:'e5sip-workspace'},[nav,E('div',{class:'e5sip-workspace-main'},Object.values(this.panes))])
        ]);
        this.update(data[1]);this.selectTab('overview');
        poll.add(function(){if(document.hidden || self.working)return Promise.resolve();return methods.status().then(checked).then(function(status){self.update(status);}).catch(function(){self.showConnectionError(true);});},5);
        return root;
    }
});
