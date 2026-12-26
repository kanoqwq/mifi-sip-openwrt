#!/bin/sh
set -eu
[ "${E5_SIP_DISPOSABLE_CONTAINER:-}" = 1 ] || { echo 'Disposable container required' >&2; exit 1; }
mkdir -p /etc/mu300
printf 'offline-fixture\n' > /etc/mu300/model
tar -xzf "$1" -C /
bin=/usr/sbin/e5-sip-gateway
"$bin" init
printf '%s\n' '{"enabled":true,"listen":"127.0.0.1:25060","realm":"fixture.local","advertise_ip":""}' | "$bin" rpc call save | grep -q '"ok":true'
"$bin" serve >/tmp/gateway.log 2>&1 &
gateway=$!
uhttpd -f -h /www -s 127.0.0.1:24443 -p 127.0.0.1:24480 -C /fixture/fixture.crt -K /fixture/fixture.key >/tmp/uhttpd.log 2>&1 &
http=$!
trap 'kill "$http" "$gateway" 2>/dev/null || :; wait 2>/dev/null || :' EXIT
n=0
until [ -S /run/e5-sip/api.sock ] && wget --no-check-certificate -qO /dev/null https://127.0.0.1:24443/luci-static/resources/e5-sip/client.py; do
 n=$((n+1)); [ "$n" -lt 15 ] || { cat /tmp/gateway.log /tmp/uhttpd.log; exit 1; }
 sleep 1
done
key=$(printf '%s\n' '{"name":"HTTPS fixture","scopes":["events.read","status.read","sms.read"],"slots":[0],"expires":""}' | "$bin" rpc call api_key_create)
token=$(printf '%s' "$key" | jsonfilter -e '@.token')
key_id=$(printf '%s' "$key" | jsonfilter -e '@.key.id')
test -n "$token"; test -n "$key_id"
printf '%s\n' '{"enabled":true}' | "$bin" rpc call api_settings | grep -q '"ok":true'
base=https://127.0.0.1:24443/cgi-bin/e5-sip-api/v1
wget --no-check-certificate -qO /tmp/status --header="Authorization: Bearer $token" "$base/status"
grep -q '"api_version":"1"' /tmp/status
wget --no-check-certificate -qO /tmp/schema --header="Authorization: Bearer $token" "$base/openapi.json"
grep -q '"openapi":"3.1.0"' /tmp/schema
grep -q 'https://127.0.0.1:24443/cgi-bin/e5-sip-api' /tmp/schema
if wget -qO /tmp/plain --header="Authorization: Bearer $token" --header='X-E5-SIP-HTTPS: 1' http://127.0.0.1:24480/cgi-bin/e5-sip-api/v1/status 2>/dev/null; then
 echo 'FAIL: spoofed HTTPS header accepted'; exit 1
fi
# Streaming must deliver before CGI exits, without waiting for its 40s lease.
wget --no-check-certificate -qO /tmp/events --header="Authorization: Bearer $token" "$base/events" &
stream=$!
sleep 2
kill -0 "$stream"
grep -q 'event: ready' /tmp/events
# LuCI/static requests must remain available while one SSE occupies CGI.
wget --no-check-certificate -qO /dev/null https://127.0.0.1:24443/luci-static/resources/view/e5-sip/api.js
printf '{"id":"%s","enabled":false}\n' "$key_id" | "$bin" rpc call api_key_update | grep -q '"ok":true'
wait "$stream"
grep -q 'event: revoked' /tmp/events
if grep -q "$token" /tmp/events /tmp/status /tmp/schema; then echo 'FAIL: secret in response'; exit 1; fi
printf '{"id":"%s"}\n' "$key_id" | "$bin" rpc call api_key_delete | grep -q '"ok":true'
printf '%s\n' '{"enabled":false}' | "$bin" rpc call api_settings | grep -q '"ok":true'
echo 'PASS: shipped ARM64 binary through stock uhttpd HTTPS, real Authorization header, absolute schema, plaintext rejection, immediate SSE flush, concurrent UI and revocation'

# Real rpcd sessions/ACLs for the global LuCI stream, independent of API keys.
mkdir -p /var/run/ubus
ubusd -s /var/run/ubus/ubus.sock >/tmp/notify-ubusd.log 2>&1 &
bus=$!
rpcd -s /var/run/ubus/ubus.sock >/tmp/notify-rpcd.log 2>&1 &
rpc=$!
trap 'kill "$rpc" "$bus" "$http" "$gateway" 2>/dev/null || :; wait 2>/dev/null || :' EXIT
n=0
until ubus -S call session create '{"timeout":60}' >/tmp/notify-session; do
 n=$((n+1)); [ "$n" -lt 15 ] || { cat /tmp/notify-rpcd.log; exit 1; }; sleep 1
done
sid=$(jsonfilter -i /tmp/notify-session -e '@.ubus_rpc_session')
test -n "$sid"
printf '{"ubus_rpc_session":"%s","scope":"ubus","objects":[["e5-sip","incoming_events"]]}\n' "$sid" >/tmp/notify-grant
ubus -S call session grant "$(cat /tmp/notify-grant)"
notify=https://127.0.0.1:24443/cgi-bin/e5-sip-notifications
if wget --no-check-certificate -qO /tmp/notify-denied "$notify" 2>/dev/null; then echo 'FAIL: anonymous incoming stream'; exit 1; fi
wget --no-check-certificate -qO /tmp/notify-events --header="Authorization: Bearer $sid" "$notify" &
notify_stream=$!
sleep 2
kill -0 "$notify_stream"
grep -q 'event: incoming' /tmp/notify-events
grep -q '"can_answer":false' /tmp/notify-events
grep -q '"can_reject":false' /tmp/notify-events
wget --no-check-certificate -qO /dev/null https://127.0.0.1:24443/luci-static/resources/preload/e5-sip-incoming.js
ubus -S call session revoke "$(cat /tmp/notify-grant)"
# Wake the existing observer with an offline file event, not AT or real calls.
mkdir -p /run/e5-voice-audio
printf '{"available":true,"observer_ready":true,"updated":%s,"calls":[]}\n' "$(date +%s)" >/run/e5-voice-audio/status.json
n=0
until grep -q 'event: expired' /tmp/notify-events; do
 n=$((n+1)); [ "$n" -lt 10 ] || { cat /tmp/notify-events; exit 1; }; sleep 1
done
wait "$notify_stream"
if grep -q "$sid" /tmp/notify-events; then echo 'FAIL: LuCI session leaked'; exit 1; fi
echo 'PASS: real rpcd read-only session, incoming SSE through uhttpd, concurrent UI, ACL revocation and no key requirement'
echo 'Offline fixture only; self-signed fixture certificate; no device, carrier, media or NV access'
