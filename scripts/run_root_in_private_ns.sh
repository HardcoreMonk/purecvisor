#!/usr/bin/env bash

set -uo pipefail

COVER_PATHS="${PCV_ROOT_NS_COVER_PATHS-/var/lib/purecvisor /var/log/purecvisor /etc/purecvisor /run/purecvisor /var/log/suricata /run/libvirt /run/openvswitch /var/lib/lxc /var/lib/libvirt/images}"

if [[ "$#" -eq 0 ]]; then
    echo "usage: run_root_in_private_ns.sh <command> [args...]" >&2
    exit 2
fi

SUPERVISOR='
import signal, subprocess, sys
child = None
pending = []
def forward(number, _frame):
    if child is None:
        pending.append(number)
    else:
        child.send_signal(number)
for number in (signal.SIGTERM, signal.SIGINT, signal.SIGHUP, signal.SIGQUIT):
    if signal.getsignal(number) != signal.SIG_IGN:
        signal.signal(number, forward)
child = subprocess.Popen(sys.argv[1:], close_fds=False)
for number in pending:
    child.send_signal(number)
code = child.wait()
sys.exit(128 - code if code < 0 else code)
'

exec sudo env PCV_NS_COVER="$COVER_PATHS" PCV_NS_SUPERVISOR="$SUPERVISOR" \
    unshare --mount --propagation private -- bash -c '
    set -u
    for p in $PCV_NS_COVER; do
        [ -d "$p" ] || continue
        mount -t tmpfs tmpfs "$p" || { echo "[root-ns] cover failed: $p" >&2; exit 97; }
        if [ "$p" = /run/libvirt ]; then mkdir -p /run/libvirt/qemu || exit 97; fi
    done
    if [ -d /sys/fs/bpf ]; then
        mount -t bpf bpf /sys/fs/bpf || { echo "[root-ns] bpffs mount failed" >&2; exit 97; }
    fi

    exec /usr/bin/python3 -I -c "$PCV_NS_SUPERVISOR" /usr/bin/prlimit --core=1:1 "$@"
' pcv-ns "$@"
