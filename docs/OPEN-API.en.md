# Open API v1

Open **Services → SIP gateway → Open API**. Start the gateway first; an API-only
application does not need a Linphone account. API access is disabled by default.
The public entry uses existing device HTTPS and a private Unix-socket bridge.
Key administration remains in authenticated LuCI/rpcd.

Create a separate key per application. Select logical slots **0 (IMEI1)** and/or
**1 (IMEI2)**, permissions and optional expiry. The full secret is shown once;
only its SHA-256 hash is persisted. Do not put it in URLs, model prompts or logs.
Download the OpenAPI JSON and Python standard-library client from the page.
Trust your device certificate; the client does not disable TLS verification.

Send `Authorization: Bearer KEY` to `/cgi-bin/e5-sip-api/v1`. The schema describes
all 26 paths, parameters, permissions, responses and events. `events.read` also
requires each event's corresponding data permission. Read and write grants are
separate. Permission and slot filters apply to pagination, audio and replay.

SMS and call actions require `request_id` in JSON: keep the same ID and content
when retrying one intent; use a new ID only for a new intent. A conflict returns
409. HTTP 202 means accepted, not carrier delivery or a connected call. Read
`GET /operations/{id}` or await `operation.completed`. Do not automatically
resubmit an uncertain result with a new ID. Pending intents become uncertain
after a service restart and are not replayed to the modem.

Completed intents are retained seven days; uncertain intents are not pruned.
There are at most 16 pending and 4096 retained intents. Accepted SMS may finish
after key revocation; revocation cannot recall a carrier submission.

`GET /events` uses SSE, with one stream per key and two per device. A stream
sends one idle comment at 25 seconds and reconnects after 40 seconds to respect
stock CGI limits. Resume using `last_event_id` in the query; keys always remain
in the Authorization header. The 512-event RAM ring supports same-process
replay. `reset` requires a fresh inbox/call snapshot. Expiry or revocation closes
the stream immediately. No AT, status or file polling is added.

Events: `ready`, `calls.changed`, `sms.received`, `operation.completed`,
`mailbox.*`, `recordings.*`, `reset`, `reconnect`, `revoked`. Recording completion
may mean success, interruption or failure; fetch the final entry by ID.

For call audio create a PCMU/8000 mono WebRTC track and an ordered data channel
named `e5sip-control`. POST `{slot,sdp}` to `/media/sessions`, set the returned
answer and wait for `media.ready`. Start sending audio (silence is sufficient).
Then POST `/calls/dial` with `{request_id,session_id,number}`, or `/calls/answer`
with the native incoming call ID. Hangup, DTMF and record_start use the owned
bridge ID from `operation.result.id`; record_stop uses the same bridge call ID,
not the recording file ID. Use `result.recording` for recording CRUD/downloads.
Only this session's calls can be controlled. Key permissions also apply to
commands on the data channel. Session close/revocation ends its owned call.

Voicemail settings preserve other slots. Messages and recordings support
list/get/edit/delete and authenticated audio download. Greeting uploads are
ordered and atomic. The optional original is kept byte-identical; the phone
copy must already be nonempty PCM16 mono 8000 Hz WAV. There is no fixed duration cap; the copy is bounded by the 64 MiB mailbox quota and available storage. The Python
`upload_greeting()` helper prepares the standard ZIP_STORED bundle.

```python
import os
from e5_sip_client import Client
c = Client('https://192.168.77.1/cgi-bin/e5-sip-api/v1', os.environ['E5_API_KEY'], 'device-ca.pem')
print(c.request('GET', '/status'))
for event in c.events():
    print(event)
```

Offline tests use fixtures and loopback WebRTC. They do not place carrier calls
or send real SMS, and are not hardware acceptance of the new API.

Browser requests must originate from the device's HTTPS origin; cross-site
CORS is not enabled. Native applications and server-side AI clients use HTTPS
Bearer authentication directly. `operation.completed` requires `events.read`
and the original operation's write permission, without granting unrelated reads.
