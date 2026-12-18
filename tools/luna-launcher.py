#!/usr/bin/env python3
"""Fresh installation only; no firmware, init, rootfs or Home modifications."""
import argparse, getpass, hashlib, ipaddress, pathlib, re, subprocess, sys
APP='/media/developer/apps/usr/palm/applications/tv.minilauncher.app'
DATA='/media/developer/tv.minilauncher.app-data'
EIGENE='/media/internal/minilauncher'
PACKAGE_SHA='43646086415a74f47c8246f097a370a629656f2b7950481012b40ee9b5ec4786'
NATIVE_SHA='d6f82e9dfed419288119eb56f75b98109f67a05c5bb9e7237c9389da5be9270a'
CHECK=r'''set -eu
[ "$(id -u)" = 0 ]
case "$(cat /etc/starfish-release)" in *"release 4."*) ;; *) echo "Nur webOS 4.x getestet." >&2; exit 1;; esac
[ "$(uname -m)" = armv7l ] || { echo "Nur ARMv7." >&2; exit 1; }
'''
IDENTITY=r'''
set -- $(pidof minilauncher || true)
[ "$#" = 1 ] || { echo "Luna Launcher zuerst öffnen." >&2; exit 1; }
P=$1
[ "$(stat -Lc '%d:%i' /proc/$P/exe)" = "$(stat -c '%d:%i' "$A/minilauncher")" ]
U=$(awk '/^Uid:/{print $3}' /proc/$P/status)
G=$(awk '/^Gid:/{print $3}' /proc/$P/status)
case "$U:$G" in *[!0-9:]*|:*) exit 1;; esac
[ "$U" -gt 0 ] && [ -n "$G" ]
[ "$(stat -c '%d:%i' /media/developer)" = "$(stat -c '%d:%i' /proc/$P/root/media/developer)" ]
M=$(awk -v path="$D" '($5=="/" || path==$5 || index(path,$5 "/")==1) && length($5)>l {l=length($5);opts=$6} END {print opts}' /proc/$P/mountinfo)
case ",$M," in *,rw,*) ;; *) exit 1;; esac
'''
def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--tv',required=True,help='IPv4-Adresse des eigenen TV')
    p.add_argument('action',choices=['install','prepare','voice-config','voice-off','diag'])
    p.add_argument('--package',type=pathlib.Path)
    a=p.parse_args()
    ip=ipaddress.IPv4Address(a.tv)
    if not ip.is_private or ip.is_loopback or ip.is_link_local: p.error('Lokale IPv4-Adresse erforderlich.')
    def ssh(cmd, data=None, capture=False, timeout=160):
        return subprocess.run(['ssh','-o','BatchMode=yes','-o','StrictHostKeyChecking=yes','-o','ConnectTimeout=10','root@'+str(ip),cmd],input=data,stdout=subprocess.PIPE if capture else None,check=True,timeout=timeout).stdout
    pre=CHECK+f'\nA={APP}\nD={DATA}\nE={EIGENE}\n'
    verified=pre+f'''[ -f "$A/minilauncher" ] && [ ! -L "$A/minilauncher" ]
[ "$(sha256sum "$A/minilauncher" | cut -d ' ' -f1)" = {NATIVE_SHA} ]
'''
    if a.action=='install':
        if not a.package: p.error('--package benötigt')
        b=a.package.read_bytes()
        if hashlib.sha256(b).hexdigest()!=PACKAGE_SHA: p.error('Paket-Prüfsumme falsch.')
        fresh=pre+'''for f in "$A" "$D" "$E" /media/cryptofs/apps/usr/palm/applications/tv.minilauncher.app; do
 [ ! -e "$f" ] && [ ! -L "$f" ] || { echo "Vorhandene Launcher-Daten: kein automatisches Update." >&2; exit 1; }
done
'''
        ssh(fresh+'echo "TV-Prüfung OK. Keine vorhandenen Luna-Launcher-Daten."')
        print('Nur App installieren. Home-Zuordnung bleibt unverändert. Root-TV muss bereits eingerichtet sein.')
        if input('INSTALLIEREN eingeben: ')!='INSTALLIEREN': return
        ssh(fresh+f'''umask 077
T=$(mktemp -d /tmp/luna-install-XXXXXX)
P=
trap 'if [ -n "$P" ]; then kill "$P" 2>/dev/null || true; wait "$P" 2>/dev/null || true; fi; rm -f "$T/luna.ipk" "$T/install.log"; rmdir "$T"' EXIT
cat > "$T/luna.ipk"
[ "$(sha256sum "$T/luna.ipk" | cut -d ' ' -f1)" = {PACKAGE_SHA} ]
# App install service must be able to read the package.
chmod 755 "$T"
chmod 644 "$T/luna.ipk"
luna-send -i luna://com.webos.appInstallService/dev/install '{{"id":"tv.minilauncher.app","ipkUrl":"'"$T/luna.ipk"'","subscribe":true}}' > "$T/install.log" 2>&1 &
P=$!
N=0; OK=0
while [ "$N" -lt 120 ]; do
 TLOG=$(tr -d ' \n\t' < "$T/install.log")
 case "$TLOG" in *'"returnValue":false'*|*'"errorCode":'*|*FAILED*|*failed*) break;; *'"statusValue":30'*|*'"statusValue":31'*) OK=1;break;; esac
 N=$((N+1)); sleep 1
done
[ "$OK" = 1 ] || {{ echo "Installation nicht bestätigt. Bitte LG Home beibehalten." >&2; exit 1; }}
[ "$(sha256sum "$A/minilauncher" | cut -d ' ' -f1)" = {NATIVE_SHA} ]
[ ! -e "$E" ] && [ ! -L "$E" ]
mkdir -m 755 "$E"
(umask 022; set -C; printf 'aus\n' > "$E/schliessen.txt")
echo "Installiert und SHA verifiziert. Jetzt aus der App-Liste öffnen, dann prepare."
''',b)
    elif a.action=='prepare':
        ssh(verified+IDENTITY+r'''
[ ! -L "$D" ]
if [ ! -e "$D" ]; then mkdir -m 700 "$D"; chown "$U:$G" "$D"; fi
[ -d "$D" ] && [ "$(stat -c '%u:%g' "$D")" = "$U:$G" ]
[ "$(stat -c '%a' "$D")" = 700 ]
[ -d "$E" ] && [ ! -L "$E" ]
[ -f "$E/schliessen.txt" ] && [ ! -L "$E/schliessen.txt" ]
echo "Privater App-Datenbereich OK. Launcher neu öffnen und Funktionen testen."
''')
    elif a.action=='voice-config':
        url=input('Eigene Worker-HTTPS-Adresse: ').strip().rstrip('/')
        if not re.fullmatch(r'https://[A-Za-z0-9-]+(?:\.[A-Za-z0-9-]+)+',url) or len(url)>250: p.error('Nur HTTPS-Origin ohne Pfad.')
        key=getpass.getpass('TV_KEY (32 Hex-Zeichen): ').strip()
        if not re.fullmatch(r'[0-9a-f]{32}',key): p.error('Schlüssel ungültig.')
        ssh(verified+IDENTITY+r'''
[ -d "$E" ] && [ ! -L "$E" ]
[ ! -L "$E/mond.txt" ]
if [ -e "$E/mond.txt" ]; then echo "Vorhandene Kopplung: zuerst voice-off." >&2; exit 1; fi
umask 077
T=$(mktemp "$E/.mond-XXXXXX")
trap 'rm -f "$T"' EXIT
cat > "$T"
chmod 600 "$T"
chown "$U:$G" "$T"
ln "$T" "$E/mond.txt"
echo "Kopplung gespeichert. Andere App öffnen, dann Launcher erneut öffnen."
''',f'adresse={url}\nschluessel={key}\n'.encode())
    elif a.action=='voice-off':
        if input('Sprachverbindung entfernen? Tippe JA: ')!='JA': return
        ssh(verified+r'''
[ -d "$E" ] && [ ! -L "$E" ]
[ ! -L "$E/mond.txt" ]
if [ -f "$E/mond.txt" ]; then rm "$E/mond.txt"; fi
echo "Kopplung entfernt. Launcher beenden und neu öffnen; Worker-Schlüssel widerrufen."
''')
    else:
        ssh(verified+r'''
free -m
uptime
set -- $(pidof minilauncher || true)
if [ "$#" = 1 ]; then
 grep -E '^(VmRSS|VmHWM|VmSwap|Threads):' /proc/$1/status
 awk '/^Pss:/{s+=$2}END{print "PSS KiB:",s}' /proc/$1/smaps
fi
''')
if __name__=='__main__':
    try: main()
    except (ValueError,OSError,subprocess.SubprocessError) as e:
        print("Abbruch; TV-Zustand prüfen, LG Home beibehalten:",e,file=sys.stderr);sys.exit(1)
