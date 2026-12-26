'use strict';
'require baseclass';

var loading={};
function library(file,global){
 if(window[global])return Promise.resolve(window[global]);
 if(loading[file])return loading[file];
 loading[file]=new Promise(function(resolve,reject){
  var script=document.createElement('script'),timer=window.setTimeout(function(){fail();},12000);
  function fail(){window.clearTimeout(timer);script.remove();delete loading[file];reject(new Error(_('The local audio library could not be loaded. Refresh the page and try again.')));}
  script.src=L.resource('e5-sip/vendor/'+file);script.onload=function(){window.clearTimeout(timer);if(window[global])resolve(window[global]);else fail();};script.onerror=fail;document.head.appendChild(script);
 });return loading[file];
}
function release(audio){
 audio._waveGeneration=(audio._waveGeneration||0)+1;
 if(audio._observer)audio._observer.disconnect();audio._observer=null;
 if(audio._wave)audio._wave.destroy();audio._wave=null;
 if(audio._waveNode)audio._waveNode.remove();audio._waveNode=null;
 if(audio._rate)audio._rate.remove();audio._rate=null;
 try{audio.pause();audio.removeAttribute('src');audio.load();}catch(e){}
}
function Sounds(){this.context=null;this.loop=null;this.closed=false;this.muted=false;}
Sounds.prototype.setMuted=function(muted){this.muted=muted;if(muted)this.stopRingback();};
Sounds.prototype.prime=function(){
 if(this.closed)return null;
 var C=window.AudioContext||window.webkitAudioContext;if(!C)return null;
 if(!this.context)this.context=new C();
 if(this.context.state==='suspended')this.context.resume().catch(function(){});
 return this.context;
};
Sounds.prototype.beep=function(frequencies,start,duration){
	if(this.muted)return;
 var c=this.prime();if(!c)return;
 frequencies.forEach(function(f){var o=c.createOscillator(),g=c.createGain(),t=c.currentTime+start;o.frequency.value=f;g.gain.setValueAtTime(0,t);g.gain.linearRampToValueAtTime(.035/frequencies.length,t+.008);g.gain.setValueAtTime(.035/frequencies.length,t+duration-.015);g.gain.linearRampToValueAtTime(0,t+duration);o.connect(g);g.connect(c.destination);o.start(t);o.stop(t+duration+.01);});
};
Sounds.prototype.key=function(key){var i='123456789*0#'.indexOf(key);if(i>=0)this.beep([[697,770,852,941][Math.floor(i/3)],[1209,1336,1477][i%3]],0,.13);};
Sounds.prototype.ringback=function(){
	if(this.muted)return;
 if(this.loop)return;var c=this.prime();if(!c)return;
 var n=c.sampleRate*5,b=c.createBuffer(1,n,c.sampleRate),a=b.getChannelData(0);
 for(var i=0;i<c.sampleRate;i++){var fade=Math.min(1,i/(c.sampleRate*.01),(c.sampleRate-i)/(c.sampleRate*.01));a[i]=.035*fade*Math.sin(2*Math.PI*425*i/c.sampleRate);}
 var s=c.createBufferSource();s.buffer=b;s.loop=true;s.connect(c.destination);s.start();this.loop=s;
};
Sounds.prototype.stopRingback=function(){if(this.loop){try{this.loop.stop();this.loop.disconnect();}catch(e){}this.loop=null;}};
Sounds.prototype.ended=function(){this.stopRingback();for(var i=0;i<3;i++)this.beep([425],i*.24,.14);};
Sounds.prototype.incoming=function(){this.beep([660],0,.2);this.beep([660],.3,.2);};
Sounds.prototype.destroy=function(){this.stopRingback();this.closed=true;if(this.context)this.context.close().catch(function(){});this.context=null;};

// Signal-only analysers. Neither input is connected to the destination: no
// microphone sidetone, extra playback, recording, or change to WebRTC routing.
function Levels(paint){
 this.paint=paint;this.nodes={};this.frame=null;this.last=0;this.closed=false;
 var C=window.AudioContext||window.webkitAudioContext;
 try{this.context=C?new C():null;}catch(e){this.context=null;}
 var self=this;
 this.visibility=function(){if(!document.hidden)self.resume();self.tick();};document.addEventListener('visibilitychange',this.visibility);
 if(this.context)this.context.onstatechange=function(){if(!document.hidden)self.resume();self.tick();};
 this.resume();
}
Levels.prototype.resume=function(){
 var self=this,c=this.context;
 if(this.closed||!c||this.resuming||(c.state!=='suspended'&&c.state!=='interrupted'))return;
 this.resuming=true;
 c.resume().then(function(){self.resuming=false;self.tick();},function(){self.resuming=false;});
};
Levels.prototype.attach=function(key,stream){
 var old=this.nodes[key];if(old){try{old.source.disconnect();old.analyser.disconnect();}catch(e){}}
 delete this.nodes[key];
 try{var c=this.context;if(c&&c.createMediaStreamSource&&c.createAnalyser){var source=c.createMediaStreamSource(stream),analyser=c.createAnalyser();analyser.fftSize=256;source.connect(analyser);this.nodes[key]={source:source,analyser:analyser,data:new Float32Array(analyser.fftSize),bytes:new Uint8Array(analyser.fftSize),enabled:true};}}
 catch(e){}
 this.resume();this.tick();
};
Levels.prototype.enable=function(key,enabled){if(this.nodes[key])this.nodes[key].enabled=enabled;this.tick();};
Levels.prototype.tick=function(now){
 if(this.frame!=null)window.cancelAnimationFrame(this.frame);this.frame=null;if(this.closed)return;
 // Browsers throttle background animation. Retain the last reading instead of
 // reporting that the call/audio paused; visibility never changes media tracks.
 if(document.hidden)return;
 var self=this,running=!!(this.context&&this.context.state==='running');
 if(!running||!now||now-this.last>=100){this.last=now||0;
  ['input','output'].forEach(function(key){var n=self.nodes[key],rms=0,available=!!n;
   if(n&&n.enabled&&running){var data=n.data;if(n.analyser.getFloatTimeDomainData)n.analyser.getFloatTimeDomainData(data);else if(n.analyser.getByteTimeDomainData){n.analyser.getByteTimeDomainData(n.bytes);for(var i=0;i<data.length;i++)data[i]=(n.bytes[i]-128)/128;}for(var j=0;j<data.length;j++)rms+=data[j]*data[j];rms=Math.sqrt(rms/data.length);}
   var db=rms>0?Math.min(0,20*Math.log10(rms)):-Infinity;
   self.paint(key,{available:available,running:running,db:db,level:Math.max(0,Math.min(100,(db+60)/60*100))});
  });
 }
 if(!document.hidden&&window.requestAnimationFrame&&Object.keys(this.nodes).length)this.frame=window.requestAnimationFrame(function(t){self.tick(t);});
};
Levels.prototype.close=function(){this.closed=true;if(this.frame!=null)window.cancelAnimationFrame(this.frame);this.frame=null;document.removeEventListener('visibilitychange',this.visibility);Object.keys(this.nodes).forEach(function(k){try{this.nodes[k].source.disconnect();this.nodes[k].analyser.disconnect();}catch(e){}},this);this.nodes={};if(this.context){this.context.onstatechange=null;this.context.close().catch(function(){});}this.context=null;};
return baseclass.extend({
 levels:function(paint){return new Levels(paint);},
 sounds:function(){return new Sounds();},
 adapter:function(){return library('webrtc-adapter.js','adapter');},
 packGreeting:function(call,source,mime){return library('fflate.js','fflate').then(function(zip){return zip.zipSync({'call.wav':call,'source':source,'meta.json':zip.strToU8(JSON.stringify({version:1,mime:mime}))},{level:0});});},
 enhance:function(audio,blob){
  if(!audio.parentNode)return Promise.resolve();
  var generation=audio._waveGeneration=(audio._waveGeneration||0)+1;
  if(audio._observer)audio._observer.disconnect();
  var modal=audio.closest&&audio.closest('.modal'),overlay=modal&&modal.parentNode;
  if(overlay&&window.MutationObserver){var observer=new window.MutationObserver(function(){if(!audio.isConnected||window.getComputedStyle(overlay).display==='none')release(audio);});observer.observe(document.body,{attributes:true,attributeFilter:['class']});observer.observe(overlay,{childList:true});audio._observer=observer;}

  if(audio._wave){audio._wave.destroy();audio._wave=null;}
  if(audio._waveNode)audio._waveNode.remove();
  if(!audio._rate){var controls=document.createElement('label'),label=document.createElement('span'),rate=document.createElement('select');controls.className='e5sip-player-tools';label.textContent=_('Playback speed');['0.75','1','1.25','1.5','2'].forEach(function(v){var o=document.createElement('option');o.value=v;o.textContent=v+'×';rate.appendChild(o);});rate.value='1';rate.addEventListener('change',function(){audio.playbackRate=Number(rate.value);});controls.appendChild(label);controls.appendChild(rate);audio.parentNode.insertBefore(controls,audio.nextSibling);audio._rate=controls;}
  var originalURL=audio.src,node=document.createElement('div');node.className='e5sip-waveform';audio.parentNode.insertBefore(node,audio);audio._waveNode=node;
  return library('wavesurfer.min.js','WaveSurfer').then(function(WaveSurfer){
   if(!node.isConnected||generation!==audio._waveGeneration)return;
   // The constructor owns the one source load; a second loadBlob() races its
   // deferred initialization and aborts playback on current WaveSurfer.
   var style=window.getComputedStyle(node),wave=WaveSurfer.create({container:node,media:audio,mediaControls:true,url:originalURL,height:48,waveColor:style.color,progressColor:style.getPropertyValue('--sip-accent').trim()||'#14897f',cursorWidth:1,barWidth:2,barGap:2,barRadius:1,normalize:false,sampleRate:8000});
   audio._wave=wave;return new Promise(function(resolve,reject){wave.once('ready',resolve);wave.once('error',reject);wave.once('destroy',resolve);});
  }).catch(function(){if(generation!==audio._waveGeneration)return;if(audio._wave)audio._wave.destroy();audio._wave=null;node.remove();audio.src=originalURL;});
 },
 dispose:release
});
