import base64
from email.message import Message
import importlib.util
import io
import json
from pathlib import Path
import re
import tempfile
import unittest
from unittest.mock import patch
import wave
import zipfile

ROOT=Path(__file__).resolve().parents[1]
SOURCE=ROOT/'openwrt/root/www/luci-static/resources/e5-sip/client.py'
module=importlib.util.spec_from_file_location('e5_sip_client',SOURCE)
client=importlib.util.module_from_spec(module)
import sys
with patch.object(sys,'dont_write_bytecode',True):module.loader.exec_module(client)

class Response(io.BytesIO):
    def __init__(self,data,kind='application/json'):
        super().__init__(data);self.headers=Message();self.headers['Content-Type']=kind

class OpenAPI(unittest.TestCase):
    def test_schema_matches_shipped_asset_and_real_routes(self):
        raw=(ROOT/'internal/openapi/openapi.json').read_bytes()
        self.assertEqual(raw,(ROOT/'openwrt/root/www/luci-static/resources/e5-sip/openapi.json').read_bytes())
        schema=json.loads(raw);self.assertEqual(schema['openapi'],'3.1.0')
        self.assertEqual(schema['security'],[{'bearerAuth':[]}])
        self.assertEqual(len(schema['paths']),26)
        for path,ops in schema['paths'].items():
            self.assertTrue(path.startswith('/v1'))
            for method,op in ops.items():
                self.assertIn(method,['get','post','put','patch','delete'])
                self.assertIn('operationId',op)
                self.assertIn('x-permissions',op)
                self.assertIn('default',op['responses'])
        self.assertIn('text/event-stream',schema['paths']['/v1/events']['get']['responses']['200']['content'])
        self.assertIn('request_id',schema['components']['schemas']['SendSMS']['required'])
        self.assertEqual(schema['components']['schemas']['SlotSettings']['properties']['greeting_delay_ms']['maximum'],10000)
        greeting_upload=schema['paths']['/v1/mailbox/uploads/{id}']['patch']['description']
        self.assertIn('no fixed duration cap',greeting_upload)
        self.assertNotIn('up to 30 seconds',greeting_upload)
        main=(ROOT/'cmd/e5-sip-gateway/main.go').read_text(encoding='utf-8')
        acl=json.loads((ROOT/'openwrt/root/usr/share/rpcd/acl.d/e5-sip.json').read_text(encoding='utf-8'))['luci-app-e5-sip']
        for method in ['api_status','api_keys','api_settings','api_key_create','api_key_edit','api_key_update','api_key_rotate','api_key_delete']:
            self.assertIn('"'+method+'"',main)
            self.assertIn(method,acl['read']['ubus']['e5-sip']+acl['write']['ubus']['e5-sip'])
        self.assertNotIn('api_key_create',acl['read']['ubus']['e5-sip'])
        self.assertIn("'__pycache__' not in p.parts",(ROOT/'tools/build.py').read_text(encoding='utf-8'))

    def test_client_keeps_bearer_out_of_url_and_sends_explicit_request_id(self):
        c=client.Client('https://fixture.local/cgi-bin/e5-sip-api/v1','e5api_fixture_secret')
        seen=[]
        def respond(req,**kwargs):
            seen.append(req)
            return Response(b'{"id":"fixture","state":"pending"}')
        with patch.object(c.opener,'open',side_effect=respond):
            value=c.send_sms(1,'12345','你好\nfixture',request_id='fixture-request-01')
        self.assertEqual(value['state'],'pending')
        req=seen[0];self.assertNotIn('e5api_',req.full_url)
        self.assertEqual(req.get_header('Authorization'),'Bearer e5api_fixture_secret')
        body=json.loads(req.data);self.assertEqual(body['text'],'你好\nfixture');self.assertEqual(body['request_id'],'fixture-request-01');self.assertEqual(body['slot'],1)
        with patch.object(c.opener,'open',side_effect=TimeoutError()):
            with self.assertRaises(client.RequestUncertain) as result:c.send_sms(1,'12345','fixture',request_id='fixture-request-02')
        self.assertEqual(result.exception.request_id,'fixture-request-02')
        with self.assertRaises(ValueError):client.Client('http://fixture.local','e5api_fixture')
        with self.assertRaises(TypeError):c.send_sms(1,'12345','fixture')

    def test_client_replays_cursor_and_stops_on_revocation(self):
        c=client.Client('https://fixture.local/cgi-bin/e5-sip-api','e5api_fixture')
        urls=[]
        frames=[b'event: ready\ndata: {}\n\nevent: sms.received\nid: epoch:1\ndata: {"slot":1}\n\n',b'event: revoked\ndata: {"reason":"key_revoked"}\n\n']
        def respond(req,**kwargs):urls.append(req.full_url);return Response(frames.pop(0),'text/event-stream')
        with patch.object(c.opener,'open',side_effect=respond),patch.object(client.time,'sleep'):
            rows=list(c.events())
        self.assertEqual([v['event'] for v in rows],['ready','sms.received','revoked'])
        self.assertTrue(urls[1].endswith('last_event_id=epoch%3A1'))
        self.assertFalse(any('e5api_' in u for u in urls))

    def test_client_greeting_preserves_original_and_ordered_offsets(self):
        c=client.Client('https://fixture.local/cgi-bin/e5-sip-api','e5api_fixture')
        wav=io.BytesIO()
        with wave.open(wav,'wb') as f:f.setnchannels(1);f.setsampwidth(2);f.setframerate(8000);f.writeframes(b'\0\0'*(31*8000))
        chunks=bytearray();cancelled=[]
        def request(method,path,data=None):
            if method=='POST':return {'id':'fixture'}
            if method=='DELETE':cancelled.append(path);return {'ok':True}
            self.assertEqual(data['offset'],len(chunks));chunks.extend(base64.b64decode(data['data']));return {'offset':len(chunks)}
        with tempfile.TemporaryDirectory() as temporary:
            phone=Path(temporary)/'voice.wav';source=Path(temporary)/'original.mp3';phone.write_bytes(wav.getvalue());source.write_bytes(b'ID3-original-fixture')
            with patch.object(c,'request',side_effect=request):c.upload_greeting(1,phone,source,'audio/mpeg')
        with zipfile.ZipFile(io.BytesIO(chunks)) as bundle:
            self.assertEqual(bundle.read('source'),b'ID3-original-fixture')
            self.assertEqual(bundle.read('call.wav'),wav.getvalue())
            self.assertEqual(json.loads(bundle.read('meta.json')),{'version':1,'mime':'audio/mpeg'})
        self.assertFalse(cancelled)


if __name__=='__main__':unittest.main()
