#!/bin/sh
# Run only in a disposable, network-disabled ARM64 container.
set -eu
[ "${E5_SIP_DISPOSABLE_CONTAINER:-}" = 1 ] || { echo 'Disposable container required' >&2; exit 1; }
# Make this a generic owner fixture even when the base image carries Pro
# model metadata. Never initialize DSP or open a real modem in this test.
mkdir -p /etc/mu300
printf 'offline-fixture\n' > /etc/mu300/model
tar -xzf "$1" -C /
bin=/usr/sbin/e5-sip-gateway
"$bin" init
[ "$("$bin" enabled)" = 0 ]
"$bin" rpc list | grep -q '"account"'
"$bin" rpc list | grep -q '"web_offer"'
"$bin" rpc list | grep -q '"incoming_reject"'
test -x /www/cgi-bin/e5-sip-notifications
test -s /www/luci-static/resources/preload/e5-sip-incoming.js
test -s /www/luci-static/resources/e5-sip/incoming.js
"$bin" rpc list | grep -q '"greeting_chunk"'
"$bin" rpc list | grep -q '"mailbox_audio"'
"$bin" rpc list | grep -q '"api_key_create"'
test -x /www/cgi-bin/e5-sip-api
test -s /www/luci-static/resources/view/e5-sip/api.js
test -s /www/luci-static/resources/e5-sip/openapi.json
test -s /www/luci-static/resources/e5-sip/client.py
test -z "$(find /www/luci-static/resources/e5-sip -name '*.pyc' -print)"
test -s /www/luci-static/resources/view/e5-sip/phone.js
test -s /www/luci-static/resources/view/e5-sip/mailbox.js
test -s /www/luci-static/resources/view/e5-sip/recordings.js
test -s /www/luci-static/resources/e5-sip/vendor/wavesurfer.min.js
test -s /www/luci-static/resources/e5-sip/vendor/webrtc-adapter.js
test -s /www/luci-static/resources/e5-sip/vendor/fflate.js
test -s /usr/share/e5-sip/licenses/fflate-LICENSE
test -s /usr/share/e5-sip/licenses/THIRD-PARTY-NOTICES
for language in zh-cn tr; do
    test -s /usr/lib/lua/luci/i18n/e5-sip.$language.lmo
done
test ! -e /usr/lib/lua/luci/i18n/e5-sip.en.lmo
test "$(ucode -e 'import { load_catalog, change_catalog, translate } from "luci.core"; load_catalog("tr","/usr/lib/lua/luci/i18n"); change_catalog("tr"); print(translate("SIP gateway"));')" = 'SIP ağ geçidi'
test "$(ucode -e 'import { load_catalog, change_catalog, translate } from "luci.core"; load_catalog("en","/usr/lib/lua/luci/i18n"); change_catalog("en"); print(translate("SIP gateway") || "SIP gateway");')" = 'SIP gateway'
test "$(ucode -e 'import { load_catalog, change_catalog, translate } from "luci.core"; load_catalog("zh-cn","/usr/lib/lua/luci/i18n"); change_catalog("zh-cn"); print(translate("Delay after answering (ms)"));')" = '接听后延迟（毫秒）'
# The language registration is idempotent and preserves the selected language
# and labels provided by other packages. This is a disposable offline image.
uci set luci.main=core
uci set luci.main.lang=zh_cn
uci set luci.languages=internal
uci set 'luci.languages.en=Existing English label'
uci commit luci
/bin/sh /etc/uci-defaults/95-e5-sip-i18n
test "$(uci get luci.main.lang)" = zh_cn
test "$(uci get luci.languages.en)" = 'Existing English label'
test "$(uci get luci.languages.tr)" = 'Türkçe (Turkish)'
before=$(sha256sum /etc/config/luci)
/bin/sh /etc/uci-defaults/95-e5-sip-i18n
test "$before" = "$(sha256sum /etc/config/luci)"
printf '{}\n' | "$bin" rpc call config | grep -q '"accounts":\[\]'
"$bin" probe | grep -q '"read_only":true'
printf '{}\n' | "$bin" rpc call status | grep -q '"running":false'
echo 'PASS: ARM64 init, disabled default, rpcd methods, redacted config, read-only probe and status'

# Exercise the shipped ARM64 binary through the same rpcd -> private socket
# management path. Bind SIP only to loopback, without any voice/AT provider.
printf '%s\n' '{"enabled":true,"listen":"127.0.0.1:25060","realm":"fixture.local","advertise_ip":""}' | "$bin" rpc call save | grep -q '"ok":true'
"$bin" serve > /tmp/sip-fixture-service.log 2>&1 &
service_pid=$!
trap 'kill "$service_pid" 2>/dev/null || :; wait "$service_pid" 2>/dev/null || :' EXIT
n=0
while [ ! -S /run/e5-sip/admin.sock ]; do
    n=$((n+1)); [ "$n" -lt 15 ] || { cat /tmp/sip-fixture-service.log; exit 1; }
    sleep 1
done
printf '%s\n' '{"search":"","offset":0,"ubus_rpc_session":"fixture"}' | "$bin" rpc call recordings_list | grep -q '"messages":\[\]'
printf '%s\n' '{"id":"not-a-live-call"}' | "$bin" rpc call recordings_start | grep -q 'call_not_owned'
printf '%s\n' '{"search":"","offset":0}' | "$bin" rpc call mailbox_list | grep -q '"messages":\[\]'
printf '%s\n' '{"settings":"{\"slots\":[{\"enabled\":false,\"delay\":10,\"ring_budget\":30,\"max_seconds\":120},{\"enabled\":false,\"delay\":10,\"ring_budget\":30,\"max_seconds\":120}]}"}' | "$bin" rpc call mailbox_save | grep -q '"ok":true'
printf '%s\n' '{"slot":1,"offset":0}' | "$bin" rpc call greeting_audio | grep -q '"data":"'
printf '%s\n' '{"slot":1,"offset":0,"original":true}' | "$bin" rpc call greeting_audio | grep -q '"mime":"audio/wav"'
printf '%s\n' '{"id":"../config.json","offset":0}' | "$bin" rpc call mailbox_audio | grep -q '"ok":false'
# Only a disposable read-only credential is used. It never touches a modem,
# leaves this container, or appears in build logs. API creation stays opt-in.
printf '{}\n' | "$bin" rpc call api_status | grep -q '"enabled":false'
key=$(printf '%s\n' '{"name":"offline-smoke","scopes":["status.read"],"slots":[0],"expires":""}' | "$bin" rpc call api_key_create)
token=$(printf '%s' "$key" | jsonfilter -e '@.token')
key_id=$(printf '%s' "$key" | jsonfilter -e '@.key.id')
test -n "$token"; test -n "$key_id"
printf '{}\n' | "$bin" rpc call api_status | grep -q '"enabled":false'
HTTPS=on REQUEST_METHOD=GET REQUEST_URI=/cgi-bin/e5-sip-api/v1/status HTTP_AUTHORIZATION="Bearer $token" "$bin" api-http | grep -q 'Status: 401'
printf '%s\n' '{"enabled":true}' | "$bin" rpc call api_settings | grep -q '"ok":true'
HTTPS=on REQUEST_METHOD=GET REQUEST_URI=/cgi-bin/e5-sip-api/v1/status HTTP_HOST=fixture.local HTTP_AUTHORIZATION="Bearer $token" "$bin" api-http | grep -q '"api_version":"1"'
HTTPS=on REQUEST_METHOD=GET REQUEST_URI=/cgi-bin/e5-sip-api/v1/sms HTTP_AUTHORIZATION="Bearer $token" "$bin" api-http | grep -q 'Status: 403'
HTTPS=off REQUEST_METHOD=GET REQUEST_URI=/cgi-bin/e5-sip-api/v1/status HTTP_AUTHORIZATION="Bearer $token" "$bin" api-http | grep -q 'Status: 426'
printf '{"id":"%s"}\n' "$key_id" | "$bin" rpc call api_key_delete | grep -q '"ok":true'
HTTPS=on REQUEST_METHOD=GET REQUEST_URI=/cgi-bin/e5-sip-api/v1/status HTTP_AUTHORIZATION="Bearer $token" "$bin" api-http | grep -q 'Status: 401'
printf '%s\n' '{"enabled":false}' | "$bin" rpc call api_settings | grep -q '"ok":true'
unset token key key_id
echo 'PASS: installed ARM64 Open API defaults, private CGI bridge, scoped key, HTTPS enforcement and revocation'
kill "$service_pid"
wait "$service_pid"
trap - EXIT
echo 'PASS: installed ARM64 web/mailbox methods, isolated control socket, private greeting playback and traversal rejection'
