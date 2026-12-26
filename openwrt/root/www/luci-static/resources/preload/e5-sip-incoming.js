'use strict';
'require baseclass';
'require e5-sip.incoming as incoming';

// LuCI's native preload directory is loaded by every theme after login.
return baseclass.extend({__init__:function(){incoming.start();}});
