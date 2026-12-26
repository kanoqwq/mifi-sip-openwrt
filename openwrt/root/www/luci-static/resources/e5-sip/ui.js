'use strict';
'require baseclass';
'require ui';

// Shared LuCI presentation primitives. No RPC, modem state or timers here.
function attributes(options) {
 ['disabled','hidden','autofocus','required','readonly','multiple'].forEach(function(name){if(options[name]===false)delete options[name];});
 return options;
}
return baseclass.extend({
 stylesheet: function() {
  // The build fills this content digest for every page, independently of the
  // firmware's LuCI version. Plugin upgrades must not reuse an older CSS file.
  return E('link', {rel:'stylesheet',href:L.resource('e5-sip/style.css')+'?v=__E5_SIP_STYLE_DIGEST__'});
 },
 button: function(text, action, primary, attrs) {
  var options=Object.assign({type:'button', class:'cbi-button '+(primary?'cbi-button-action':'cbi-button-neutral'), click:action}, attrs || {});
  // HTML boolean attributes are true by presence, including disabled="false".
  // LuCI's E() serializes attributes, so omit false rather than stringifying it.
  return E('button', attributes(options), text);
 },
 input: function(type, value, attrs) {
  return E('input', attributes(Object.assign({type:type,value:value || ''},attrs || {})));
 },
 field: function(label, node, help) {
  return E('label', {class:'e5sip-field'}, [E('span', {class:'e5sip-label'}, label), node, help ? E('small', {}, help) : '']);
 },
 badge: function(text, state) {
  return E('span', {class:'e5sip-badge '+(state || '')}, text);
 },
 panel: function(title, description, children) {
  return E('section', {class:'e5sip-panel'}, [E('div', {class:'e5sip-section-title'}, [E('h3', {}, title), description ? E('p', {class:'e5sip-muted'}, description) : ''])].concat(children || []));
 },
 header: function(title, description, actions) {
  // Aurora styles every <header> as sticky site navigation. Page titles belong
  // in normal flow; keep this shared primitive clear of the theme's selector.
  return E('div', {class:'e5sip-page-header'}, [
   E('div', {class:'e5sip-header-copy'}, [E('h2', {}, title), description ? E('p', {}, description) : '']),
   actions && actions.length ? E('div', {class:'e5sip-header-actions'}, actions) : ''
  ]);
 },
 modal: function(title, children) { return ui.showModal(title, children, 'e5sip-modal'); }
});
