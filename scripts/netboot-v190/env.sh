#!/usr/bin/env bash
# Isolated WSL/QEMU boot LAN. Never touches host eth0, routes or DHCP.
set -Eeuo pipefail
BASE="${BM19_BASE:-$HOME/baremetal/netboot-v190}"
NS=bm19
BR=br-baremetal
TAP=tap-bm0
IP=192.168.190.1
ME=$(id -un)
GROUP=$(id -gn)
MODE=${2:-http}
case "$MODE" in http|pxe) ;; *) echo "Mode must be http or pxe"; exit 2;; esac
CONF="$BASE/dnsmasq-$MODE.conf"
sudo -v
ns_exists() { sudo ip netns list | awk '{print $1}' | grep -Fx "$NS" >/dev/null; }
validate_ns() {
    local names
    names=$(sudo ip -n "$NS" -o link show | awk -F': ' '{print $2}' | cut -d@ -f1 | sort)
    [[ "$names" == $'br-baremetal\nlo\ntap-bm0' ]] || { echo "Unexpected namespace interfaces; refusing"; return 1; }
    sudo ip -n "$NS" -o -4 addr show dev "$BR" | grep -F " $IP/24 " >/dev/null
    [[ -z $(sudo ip -n "$NS" route show default) ]]
    sudo ip -n "$NS" link show "$TAP" | grep -F "master $BR" >/dev/null
}
idle_tap() {
    if sudo ip -n "$NS" link show "$TAP" | grep -q LOWER_UP; then
        echo "TAP in use; stop guest before changing services"; return 1
    fi
}
# Match only processes in this namespace with our exact service arguments.
service_pids() {
    sudo /usr/bin/python3 - "$NS" "$BASE" "$1" <<'PY'
import subprocess,sys,pathlib
ns,base,kind=sys.argv[1:]
for pid in subprocess.check_output(['ip','netns','pids',ns],text=True).split():
    try:
        args=pathlib.Path('/proc',pid,'cmdline').read_bytes().decode().rstrip('\0').split('\0')
        comm=pathlib.Path('/proc',pid,'comm').read_text().strip()
    except (OSError,UnicodeError): continue
    if kind=='dns' and comm=='dnsmasq' and any(a in args for a in ('--conf-file='+base+'/dnsmasq-http.conf','--conf-file='+base+'/dnsmasq-pxe.conf')):
        print(pid)
    if kind=='http' and comm.startswith('python3') and args[1:]==['-m','http.server','8080','--bind','192.168.190.1','--directory',base+'/http']:
        print(pid)
PY
}
stop_pid() {
    local pid=$1
    sudo kill -TERM "$pid"
    for _ in $(seq 1 40); do
        if ! sudo kill -0 "$pid" 2>/dev/null || [[ $(ps -o stat= -p "$pid" 2>/dev/null) == Z* ]]; then return 0; fi
        sleep .25
    done
    echo "Service did not stop: $pid"; return 1
}
prepare_files() {
    mkdir -p "$BASE"/{http,tftp,logs,run,scripts,probe}
    if [[ ! -f "$BASE/dnsmasq.conf" ]]; then
        cat > "$BASE/dnsmasq.conf" <<CFG
port=0
interface=$BR
bind-interfaces
except-interface=lo
user=$ME
group=$GROUP
dhcp-authoritative
dhcp-range=192.168.190.100,192.168.190.199,255.255.255.0,12h
dhcp-option=3
dhcp-option=6
enable-tftp
tftp-root=$BASE/tftp
pid-file=$BASE/run/dnsmasq.pid
dhcp-leasefile=$BASE/run/dnsmasq.leases
log-dhcp
log-facility=$BASE/logs/dnsmasq.log
CFG
    fi
    if [[ ! -f "$BASE/dnsmasq-http.conf" ]]; then
        cp "$BASE/dnsmasq.conf" "$BASE/dnsmasq-http.conf"
        cat >> "$BASE/dnsmasq-http.conf" <<'CFG'

dhcp-vendorclass=set:http,HTTPClient
dhcp-match=set:httpx64,option:client-arch,16
dhcp-option-force=tag:http,tag:httpx64,60,HTTPClient
dhcp-option-force=tag:http,tag:httpx64,67,http://192.168.190.1:8080/probe-http-x64.efi
CFG
    fi
    if [[ ! -f "$BASE/dnsmasq-pxe.conf" ]]; then
        cp "$BASE/dnsmasq.conf" "$BASE/dnsmasq-pxe.conf"
        cat >> "$BASE/dnsmasq-pxe.conf" <<'CFG'

dhcp-vendorclass=set:pxe,PXEClient
dhcp-match=set:efi64,option:client-arch,7
dhcp-match=set:efi64,option:client-arch,9
dhcp-boot=tag:pxe,tag:efi64,probe-x64.efi,,192.168.190.1
CFG
    fi
    for f in "$BASE/dnsmasq-http.conf" "$BASE/dnsmasq-pxe.conf"; do
        dnsmasq --conf-file="$f" --test
    done
    [[ -f "$BASE/http/health.txt" ]] || printf '%s\n' 'asm-llm OS Extended v1.9.0 NETBOOT OK' > "$BASE/http/health.txt"
    # Build missing probes only. Preserve already verified probe binaries.
    local mode file marker
    for mode in http pxe; do
        if [[ "$mode" == http ]]; then file="$BASE/http/probe-http-x64.efi"; marker=BM19_HTTP_PROBE_OK
        else file="$BASE/tftp/probe-x64.efi"; marker=BM19_PXE_PROBE_OK; fi
        if [[ ! -s "$file" ]]; then
            cat > "$BASE/probe/env-$mode.c" <<C
static void put(char c) {
    unsigned char s;
    do { __asm__ volatile("inb %w1,%0":"=a"(s):"Nd"(0x3fd)); } while (!(s&0x20));
    __asm__ volatile("outb %0,%w1"::"a"(c),"Nd"(0x3f8));
}
unsigned long long efi_main(void *image,void *system) {
    const char *s="$marker\\r\\n";
    (void)image;(void)system;
    while (*s) put(*s++);
    return 0;
}
C
            clang --target=x86_64-pc-windows-msvc -ffreestanding -fno-builtin -fno-stack-protector -mno-red-zone -O2 -c "$BASE/probe/env-$mode.c" -o "$BASE/probe/env-$mode.obj"
            lld-link /machine:x64 /subsystem:efi_application /entry:efi_main /nodefaultlib /fixed:no /out:"$file.tmp" "$BASE/probe/env-$mode.obj"
            mv "$file.tmp" "$file"
        fi
    done
}
start() {
    prepare_files
    if ! ns_exists; then
        sudo ip netns add "$NS"
        sudo ip -n "$NS" link add "$BR" type bridge
        sudo ip -n "$NS" addr add "$IP/24" dev "$BR"
        sudo ip netns exec "$NS" ip tuntap add dev "$TAP" mode tap user "$ME"
        sudo ip -n "$NS" link set "$TAP" master "$BR"
        for dev in lo "$BR" "$TAP"; do sudo ip -n "$NS" link set "$dev" up; done
    fi
    validate_ns
    idle_tap
    local dns http pid
    dns=$(service_pids dns); http=$(service_pids http)
    if [[ -n "$dns" ]]; then
        [[ "$dns" =~ ^[0-9]+$ ]]
        sudo cat "/proc/$dns/cmdline" | tr '\0' '\n' | grep -Fx -- "--conf-file=$CONF" >/dev/null || { echo "Other mode running; stop first"; return 1; }
    else
        # Refuse to compete with an unrecognized DHCP service.
        if sudo ip netns exec "$NS" ss -H -lun 'sport = :67' | grep -q .; then echo "Unknown DHCP service"; return 1; fi
        sudo ip netns exec "$NS" dnsmasq --conf-file="$CONF"
    fi
    if [[ -z "$http" ]]; then
        if sudo ip netns exec "$NS" ss -H -ltn 'sport = :8080' | grep -q .; then echo "Unknown HTTP service"; return 1; fi
        sudo ip netns exec "$NS" runuser -u "$ME" -- sh -c 'nohup python3 -m http.server 8080 --bind 192.168.190.1 --directory "$1" >> "$2" 2>&1 < /dev/null &' sh "$BASE/http" "$BASE/logs/http.log"
    fi
    for _ in $(seq 1 20); do
        if sudo ip netns exec "$NS" curl --noproxy '*' -fsS --max-time 2 "http://$IP:8080/health.txt"; then
            echo "NETBOOT START: PASS ($MODE)"; return 0
        fi
        sleep .25
    done
    echo "HTTP health failed"; return 1
}
stop() {
    ns_exists || { echo "Namespace absent"; return 0; }
    validate_ns; idle_tap
    local dns http pid
    dns=$(service_pids dns); http=$(service_pids http)
    for pid in $dns $http; do stop_pid "$pid"; done
    [[ -z $(sudo ip netns exec "$NS" ss -H -lun 'sport = :67') ]]
    [[ -z $(sudo ip netns exec "$NS" ss -H -ltn 'sport = :8080') ]]
    echo "NETBOOT STOP: PASS (namespace retained)"
}
status() {
    ns_exists || { echo "Namespace absent"; return 1; }
    validate_ns
    sudo ip -n "$NS" -br addr
    sudo ip -n "$NS" route
    sudo ip netns exec "$NS" ss -lntup
    echo "Managed DHCP PID: $(service_pids dns)"
    echo "Managed HTTP PID: $(service_pids http)"
    sudo ip netns exec "$NS" curl --noproxy '*' -fsS --max-time 3 "http://$IP:8080/health.txt"
}
case "${1:-status}" in
    start) start;;
    stop) stop;;
    status) status;;
    *) echo "Usage: $0 {start [http|pxe]|stop|status}"; exit 2;;
esac
