#!/bin/sh
set -eu
cd /mnt/us/extensions/InkPanel
[ -s panel.key ] && [ -s nas.pem ] || exit 1
[ -s nas-url.conf ] || exit 1
url=$(cat nas-url.conf)
case "$url" in https://*/api/codex) ;; *) exit 1 ;; esac
key=$(cat panel.key)
case "$key" in *[!0-9a-f]*|'') exit 1 ;; esac
[ "${#key}" -eq 64 ] || exit 1
printf 'header = "X-Panel-Key: %s"\n' "$key" | /usr/bin/curl -q -K - -fsS --noproxy '*' --cacert ./nas.pem --connect-timeout 3 --max-time 7 --max-filesize 262143 -H 'Accept: text/x-inkpanel-v6' "$url"
