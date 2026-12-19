#!/bin/sh
cd /mnt/us/extensions/InkPanel || exit 1
exec 9>/tmp/inkpanel.lock
flock -n 9 || exit 0
if pidof inkpanel >/dev/null; then exit 0; fi
exec >/tmp/inkpanel.log 2>&1
if [ ! -x /mnt/us/libkh/bin/fbink ]; then
    eips 3 6 "InkPanel: FBInk missing"
    exit 1
fi
# Allow KUAL and the home screen to finish repainting.
sleep 2
child=
cleanup() {
    if [ -n "$child" ]; then
        kill -TERM "$child" 2>/dev/null
        wait "$child" 2>/dev/null
    fi
}
trap cleanup EXIT
trap 'exit 1' HUP TERM INT
./inkpanel --live &
child=$!
wait "$child"
rc=$?
child=
if [ "$rc" != 0 ]; then eips 3 6 "InkPanel: see /tmp/inkpanel.log"; fi
exit "$rc"