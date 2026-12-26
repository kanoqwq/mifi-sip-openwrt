const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');

class Node {
 constructor(tag) { this.tag = tag; this.children = []; this.isConnected = true; this.listeners = {}; }
 appendChild(n) { n.parentNode = this; this.children.push(n); return n; }
 insertBefore(n, before) { n.parentNode = this; this.children.splice(this.children.indexOf(before), 0, n); }
 remove() { this.isConnected = false; this.parentNode.children = this.parentNode.children.filter(n => n !== this); }
 addEventListener(name, callback) { this.listeners[name] = callback; }
 closest() { return null; }
 pause() { this.paused = true; }
 removeAttribute(name) { if (name === 'src') this.src = ''; }
 load() {}
}

async function check() {
 const document = { createElement: tag => new Node(tag) };
 let creates = 0, destroys = 0, fail = false;
 const window = {
  getComputedStyle: () => ({ color: '#888', getPropertyValue: () => '#14897f' }),
  WaveSurfer: { create(options) {
   creates++;
   assert.equal(options.url, 'blob:recording');
   assert.equal(options.mediaControls, true);
   const handlers = {}, wave = {
    once(name, callback) { handlers[name] = callback; },
    // A second explicit load interrupts the constructor's deferred URL load.
    loadBlob() { assert.fail('Do not race the framework constructor with loadBlob'); },
    destroy() { destroys++; handlers.destroy?.(); }
   };
   queueMicrotask(() => fail ? handlers.error?.(new Error('decoder unavailable')) : handlers.ready?.());
   return wave;
  } }
 };
 const source = fs.readFileSync(path.join(__dirname, '../openwrt/root/www/luci-static/resources/e5-sip/media.js'), 'utf8');
 const media = new Function('baseclass', 'window', 'document', 'L', '_', source)({ extend: x => x }, window, document, {}, x => x);
 const parent = new Node('div'), audio = parent.appendChild(new Node('audio'));
 audio.src = 'blob:recording';
 await media.enhance(audio, new Blob());
 assert.ok(audio._wave, 'framework player must survive initialization');
 await media.enhance(audio, new Blob());
 assert.equal(creates, 2);
 assert.equal(destroys, 1);
 assert.equal(parent.children.filter(n => n.className === 'e5sip-waveform').length, 1);
 assert.equal(parent.children.filter(n => n.className === 'e5sip-player-tools').length, 1);
 const select = audio._rate.children[1]; select.value = '1.5'; select.listeners.change();
 assert.equal(audio.playbackRate, 1.5);
 fail = true;
 await media.enhance(audio, new Blob());
 assert.equal(audio._wave, null);
 assert.equal(audio.src, 'blob:recording', 'decoder failure must preserve native playback');
 media.dispose(audio);
 assert.equal(audio.src, '');
 assert.equal(parent.children.length, 1);
 console.log('PASS: one framework source load, repeat playback, speed, native fallback and disposal.');
}
check().catch(error => { console.error(error); process.exitCode = 1; });
