#!/bin/sh
# Only the explicitly selected, disposable ARM64 fixture may run this script.
set -eu
[ "${E5_SIP_DISPOSABLE_CONTAINER:-}" = 1 ] || exit 1
mkdir -p /etc/mu300
printf 'offline-fixture\n' > /etc/mu300/model
apk --no-network --no-scripts add --allow-untrusted "$1"
apk info -e e5-sip-gateway
test -x /usr/sbin/e5-sip-gateway
test -x /etc/init.d/e5-sip-gateway
test -x /usr/libexec/rpcd/e5-sip
test -x /www/cgi-bin/e5-sip-notifications
test -s /usr/share/e5-sip/media/t551m.json
test -s /usr/share/e5-sip/media/u30pro.json
test -s /usr/share/e5-sip/media/f50pro.json
test -s /usr/lib/e5-sip/pro-audio/BUILD.json
test -s /usr/lib/e5-sip/mu300-audio/BUILD.json
test -s /usr/lib/e5-sip/mu300-audio/agdsp.bin
test -s /usr/libexec/e5-sip-mu300-audio
test -s /usr/libexec/e5-sip-receiver.py
python3 -c 'import fcntl, hashlib, json, pathlib, struct, subprocess'
test -s /usr/share/e5-sip/BUILD.json
test ! -e /BUILD.json
test ! -e /SHA256SUMS
/usr/sbin/e5-sip-gateway init
test "$(/usr/sbin/e5-sip-gateway enabled)" = 0
before=$(sha256sum /etc/e5-sip/config.json)
/usr/sbin/e5-sip-gateway init
test "$before" = "$(sha256sum /etc/e5-sip/config.json)"
printf '{}\n' | /usr/sbin/e5-sip-gateway rpc call status | grep -q '"running":false'
apk --no-network --no-scripts del e5-sip-gateway
test ! -e /usr/sbin/e5-sip-gateway
test "$before" = "$(sha256sum /etc/e5-sip/config.json)"
echo 'PASS: real ARM64 APK install/remove, E5/Pro/MU300 assets, donor DSP, Python dependencies, disabled default and config preservation; no hardware access'
