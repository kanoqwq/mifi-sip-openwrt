#!/usr/bin/env python3
"""Small standard-library HTTPS/SSE client for the E5 SIP Open API.

No key is stored in a file or URL. Sending SMS and call actions require the
caller to keep a request_id; a transport failure never causes a new submission.
"""
import argparse
import base64
import io
import json
import os
import ssl
import time
import urllib.error
import urllib.parse
import urllib.request
import uuid
import wave
import zipfile
from pathlib import Path

MAX_MAILBOX_BYTES = 64 * 1024 * 1024
MAX_GREETING_SOURCE_BYTES = 10 * 1024 * 1024


class APIError(Exception):
    def __init__(self, status, code):
        super().__init__(f'API {status}: {code}')
        self.status, self.code = status, code


class RequestUncertain(Exception):
    def __init__(self, request_id):
        super().__init__('Request result unknown. Check the operation or retry the same content with request_id=' + request_id)
        self.request_id = request_id


class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        # Never forward a bearer secret to a redirected host or login page.
        return None


class Client:
    def __init__(self, base_url, key, ca_file=None):
        parsed = urllib.parse.urlsplit(base_url)
        if parsed.scheme != 'https' or not parsed.hostname or parsed.username or parsed.password or parsed.query or parsed.fragment:
            raise ValueError('Use an HTTPS API base URL without credentials, query or fragment')
        if not isinstance(key, str) or not key.startswith('e5api_') or any(c in key for c in '\r\n'):
            raise ValueError('Use an API key from the Open API page')
        self.base = base_url.rstrip('/')
        if not self.base.endswith('/v1'):
            self.base += '/v1'
        self.key = key
        self.context = ssl.create_default_context(cafile=ca_file)
        self.opener = urllib.request.build_opener(urllib.request.HTTPSHandler(context=self.context), NoRedirect())

    @staticmethod
    def new_request_id():
        return str(uuid.uuid4())

    def _open(self, method, path, data=None, timeout=25):
        if not path.startswith('/') or path.startswith('//') or '..' in path.split('/'):
            raise ValueError('Use a path relative to this API')
        body = None if data is None else json.dumps(data, ensure_ascii=False).encode('utf-8')
        req = urllib.request.Request(self.base + path, body, method=method,
                                     headers={'Authorization': 'Bearer ' + self.key,
                                              'Content-Type': 'application/json', 'Accept': 'application/json'})
        try:
            return self.opener.open(req, timeout=timeout)
        except urllib.error.HTTPError as error:
            try:
                code = json.loads(error.read(16384)).get('error', {}).get('code', 'http_error')
            except (ValueError, AttributeError):
                code = 'http_error'
            raise APIError(error.code, code) from None

    def request(self, method, path, data=None):
        with self._open(method, path, data) as response:
            if response.headers.get_content_type() == 'application/json':
                return json.load(response)
            return response.read()

    def _intent(self, path, data, request_id):
        if not isinstance(request_id, str) or not 8 <= len(request_id) <= 128:
            raise ValueError('Keep a unique request_id for this intent')
        value = dict(data, request_id=request_id)
        try:
            return self.request('POST', path, value)
        except (OSError, urllib.error.URLError, TimeoutError):
            raise RequestUncertain(request_id) from None

    def send_sms(self, slot, number, text, *, request_id):
        return self._intent('/sms', {'slot': slot, 'number': number, 'text': text}, request_id)

    def call(self, action, session_id, *, request_id, **parameters):
        if action not in ('dial', 'answer', 'hangup', 'dtmf', 'record_start', 'record_stop'):
            raise ValueError('Unsupported call action')
        return self._intent('/calls/' + action, dict(parameters, session_id=session_id), request_id)

    def operation(self, operation_id):
        return self.request('GET', '/operations/' + urllib.parse.quote(operation_id, safe=''))

    def events(self, last_event_id=None):
        """One blocking SSE connection, bounded reconnects, no status polling.

        Persist each yielded event's id if replay across client restarts matters.
        A reset event means fetch a fresh inbox/state snapshot. Revoked keys and
        certificate/authentication failures stop rather than loop forever.
        """
        cursor, backoff = last_event_id, 1
        while True:
            path = '/events'
            if cursor:
                path += '?' + urllib.parse.urlencode({'last_event_id': cursor})
            try:
                with self._open('GET', path, timeout=50) as response:
                    kind, identifier, lines = '', '', []
                    for raw in response:
                        line = raw.decode('utf-8').rstrip('\r\n')
                        if not line:
                            if lines:
                                value = {'event': kind or 'message', 'data': json.loads('\n'.join(lines))}
                                if identifier:
                                    cursor = identifier
                                    value['id'] = identifier
                                if kind == 'reset':
                                    cursor = None
                                yield value
                                backoff = 1
                                if kind == 'revoked':
                                    return
                            kind, identifier, lines = '', '', []
                        elif line.startswith('event:'):
                            kind = line[6:].lstrip()
                        elif line.startswith('id:'):
                            identifier = line[3:].lstrip()
                        elif line.startswith('data:'):
                            lines.append(line[5:].lstrip())
            except APIError as error:
                if error.status not in (429, 502, 503, 504):
                    raise
            except urllib.error.URLError as error:
                if isinstance(error.reason, ssl.SSLCertVerificationError):
                    raise
            except (OSError, TimeoutError):
                pass
            time.sleep(backoff)
            backoff = min(backoff * 2, 30)

    def upload_greeting(self, slot, pcm_wav, original=None, mime='audio/wav'):
        """Upload a bounded phone WAV plus unchanged optional original bytes."""
        call = Path(pcm_wav).read_bytes()
        with wave.open(io.BytesIO(call), 'rb') as audio:
            if (audio.getnchannels(), audio.getsampwidth(), audio.getframerate()) != (1, 2, 8000) or audio.getnframes() <= 0 or len(call) > MAX_MAILBOX_BYTES:
                raise ValueError('Phone copy must be nonempty PCM16 mono 8000 Hz and fit the mailbox storage quota')
        source = Path(original).read_bytes() if original is not None else call
        if not source or len(source) > MAX_GREETING_SOURCE_BYTES:
            raise ValueError('Original must be nonempty and at most 10 MiB')
        bundle = io.BytesIO()
        with zipfile.ZipFile(bundle, 'w', compression=zipfile.ZIP_STORED) as archive:
            archive.writestr('call.wav', call)
            archive.writestr('source', source)
            archive.writestr('meta.json', json.dumps({'version': 1, 'mime': mime}))
        data = bundle.getvalue()
        if len(data) > MAX_MAILBOX_BYTES:
            raise ValueError('Prepared greeting exceeds the mailbox storage quota')
        upload = self.request('POST', f'/mailbox/greetings/{slot}/uploads')['id']
        complete = False
        try:
            for offset in range(0, len(data), 16384):
                part = data[offset:offset + 16384]
                final = offset + len(part) == len(data)
                result = self.request('PATCH', '/mailbox/uploads/' + upload,
                                      {'offset': offset, 'data': base64.b64encode(part).decode('ascii'), 'final': final})
                if result.get('offset') != offset + len(part):
                    raise ValueError('Upload acknowledgement mismatch')
            complete = True
            return result
        finally:
            if not complete:
                try:
                    self.request('DELETE', '/mailbox/uploads/' + upload)
                except (APIError, OSError, urllib.error.URLError):
                    pass


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--base', required=True)
    parser.add_argument('--ca', help='Trusted device certificate or CA file')
    parser.add_argument('command', choices=['status', 'events', 'schema'])
    args = parser.parse_args()
    client = Client(args.base, os.environ.get('E5_API_KEY', ''), args.ca)
    if args.command == 'events':
        for event in client.events():
            print(json.dumps(event, ensure_ascii=True), flush=True)
    else:
        print(json.dumps(client.request('GET', '/status' if args.command == 'status' else '/openapi.json'), ensure_ascii=True, indent=2))


if __name__ == '__main__':
    main()
