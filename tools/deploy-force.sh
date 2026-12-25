#!/bin/sh
# Deploy the built Auralis folder to an Akai Force over SSH.
#
# The plugin folder is replaced as a whole, so a stale file inside it (an old
# skin, an old .so) cannot survive an update. The previous folder is deleted
# after the swap, so the host cannot list a second, older plugin next to it.
# The exceptions are the user data
# next to the plugin: Content/ (banks, presets, samples and wavetables) and the
# runtime files Favourites.json, MidiLearn.json, LiveGraphics.json, Skin.json and
# PresetStyles.json (the
# style index, the chosen skin
# theme). They are copied into the new
# folder before the old one is moved away; everything else is taken from build/,
# never merged.
#
#   tools/deploy-force.sh              deploy, then compare every shipped file with the build
#   tools/deploy-force.sh --reboot     deploy, reboot, wait for the device, compare again
#   tools/deploy-force.sh --verify     compare the installed payload with the build, change nothing
#   tools/deploy-force.sh --dry-run    show what would be copied, change nothing
#
# Environment: VITALEON_FORCE_HOST (default 192.168.178.23),
#              VITALEON_FORCE_KEY  (default ~/.ssh/akai-force),
#              VITALEON_FORCE_DRIVE (default "/media/FORCE SSD", the internal SSD
#              name on my Force; set it to your own drive name under /media).
set -eu

HOST=${VITALEON_FORCE_HOST:-192.168.178.23}
KEY=${VITALEON_FORCE_KEY:-$HOME/.ssh/akai-force}
DRIVE=${VITALEON_FORCE_DRIVE:-/media/FORCE SSD}
NAME="AnSolas - VST - Auralis"
SRC="build/$NAME"
PLUGINS="$DRIVE/VST2 Plugins"
STAGE="$DRIVE/.auralis-stage"
reboot=no
dry=no
verify_only=no
for arg in "$@"; do
    case $arg in
        --reboot) reboot=yes ;;
        --verify) verify_only=yes ;;
        --dry-run) dry=yes ;;
        -h|--help) awk 'NR>1 && /^#/ {sub(/^# ?/,""); print; next} NR>1 {exit}' "$0"; exit 0 ;;
        *) echo "unknown option: $arg" >&2; exit 2 ;;
    esac
done

[ -f "$SRC/plugin.json" ] || { echo "no build at $SRC - run the SDK build first" >&2; exit 1; }
[ -f "$SRC/VST/vitaleon-arm32.so" ] || { echo "no arm32 binary in $SRC/VST" >&2; exit 1; }
# 0.0.23 (audit): an edited source file with a stale binary would ship the old plugin
# under the new version, and the payload comparison would still be green.
if [ "$verify_only" = no ]; then
    stale=$(find src -type f -newer "$SRC/VST/vitaleon-arm32.so" -print 2>/dev/null | head -n 1)
    if [ -n "$stale" ]; then
        echo "FAIL: $stale is newer than the built binary - run the SDK build first" >&2
        exit 1
    fi
    # The same trap one file over: an edited generator with the old skins in build/ would
    # ship the previous surface under the new version and the payload comparison would agree.
    stale=$(find tools/generate_surface.py tools/generate_skin_plain.py tools/generate_skin_variants.py -newer skins/TUI.json -print 2>/dev/null | head -n 1)
    if [ -n "$stale" ]; then
        echo "FAIL: $stale is newer than the generated skins - regenerate before deploying" >&2
        exit 1
    fi
    # Two more of the same trap, which no file time can tell apart: a manifest
    # edited in the repository without a rebuild would deploy the previous version,
    # name or description under the new one, and a repainted surface or a theme
    # chosen with select_skin.py leaves every skin JSON identical while the shipped
    # pixels are the previous ones. The build's own copies are compared here,
    # content against content, not their age.
    manifest_skew=$(python3 - "$SRC" <<'PY'
import json, pathlib, sys

build = pathlib.Path(sys.argv[1])
# The four keys that only a --desktop build appends; build.py writes every other
# key and value verbatim, so any other difference means the build predates the
# repository.
desktop = {"macOS-arm64", "macOS-intel64", "windows-intel64", "windows-arm64"}

try:
    repo = json.loads(pathlib.Path("plugin.json").read_text(encoding="utf-8"))
    built = json.loads((build / "plugin.json").read_text(encoding="utf-8"))
except (OSError, ValueError) as e:
    print("cannot read plugin.json: %s" % e)
    sys.exit(0)
if {key: value for key, value in built.items() if key not in desktop} != repo:
    print("the build's plugin.json is not the repository's")
PY
)
    if [ -n "$manifest_skew" ]; then
        echo "FAIL: the build does not carry the repository manifest - run the SDK build first" >&2
        echo "      $manifest_skew" >&2
        exit 1
    fi
    # The shipped skin is the folder, not its JSONs: the 0.0.24 row markers were a
    # repaint alone, so a surface regenerated without the second build kept every
    # JSON identical and shipped the previous pixels. Finder metadata is skipped, as
    # the upload skips it.
    skins_skew=$(diff -rq -x .DS_Store -x '._*' -x Thumbs.db skins "$SRC/Plugin Skins" 2>&1 | head -n 5)
    if [ -n "$skins_skew" ]; then
        echo "FAIL: the skins in the build do not match skins/ - run the SDK build first" >&2
        printf '%s\n' "$skins_skew" | sed 's/^/      /' >&2
        exit 1
    fi
fi

SSH="ssh -i $KEY -o IdentitiesOnly=yes -o PreferredAuthentications=publickey -o PasswordAuthentication=no -o StrictHostKeyChecking=accept-new -o BatchMode=yes -o ConnectTimeout=10 root@$HOST"
q() { printf "'%s'" "$(printf '%s' "$1" | sed "s/'/'\\\\''/g")"; }

# ---- what was shipped -------------------------------------------------------
# A directory swap can hide a truncated upload or a bad write on a removable
# drive: the plugin then starts with a missing skin image or a stale binary, and
# the script would still have printed "installed". Every shipped file is hashed
# here, a few thousand of them in a few seconds, and the run fails on a single
# difference instead of leaving two md5 lines for someone to compare by eye.
# One list feeds both sides, so a new folder cannot be hashed locally and
# forgotten on the device; Content/ is user data and is not part of the build, so
# it is not compared. Finder metadata is skipped on both sides: tar never ships
# it, and a stray .DS_Store would otherwise fail every later run.
PAYLOAD='plugin.json|version.xml|VST|Plugin Skins'
payload_manifest() {
    python3 - "$SRC" "$PAYLOAD" <<'PY'
import hashlib, pathlib, sys
root = pathlib.Path(sys.argv[1])
files = []
for part in sys.argv[2].split('|'):
    path = root / part
    files += [path] if path.is_file() else sorted(path.rglob('*'))
rows = [(str(p.relative_to(root)), hashlib.md5(p.read_bytes()).hexdigest())
        for p in files
        if p.is_file() and p.name != '.DS_Store' and not p.name.startswith('._')]
for name, digest in sorted(rows):
    print(f'{digest}  {name}')
PY
}
payload_find_args() {
    old_ifs=$IFS
    IFS='|'
    for part in $PAYLOAD; do printf '%s ' "$(q "$part")"; done
    IFS=$old_ifs
}
installed_manifest() {
    $SSH "cd $(q "$PLUGINS/$NAME") && find $(payload_find_args) -type f ! -name '.DS_Store' ! -name '._*' -exec md5sum {} + | sort -k 2"
}
compare_payload() {
    # Name the two states that used to surface as "the files differ": an unreachable
    # Force and a drive that is not mounted.
    if ! $SSH true 2>/dev/null; then
        echo "FAIL: the Force is not answering at $HOST" >&2
        echo "      ssh -i $KEY root@$HOST" >&2
        return 1
    fi
    if ! $SSH "test -d $(q "$PLUGINS/$NAME")" 2>/dev/null; then
        echo "FAIL: no plugin folder on the device: $PLUGINS/$NAME" >&2
        echo "      is the drive mounted, and is its name under /media the same? (ls /media on the Force)" >&2
        echo "      set VITALEON_FORCE_DRIVE to your drive name, e.g. VITALEON_FORCE_DRIVE=\"/media/<name>\"" >&2
        return 1
    fi
    payload_manifest > /tmp/auralis-payload-local.txt
    installed_manifest > /tmp/auralis-payload-device.txt
    if ! diff -u /tmp/auralis-payload-local.txt /tmp/auralis-payload-device.txt > /tmp/auralis-payload.diff; then
        echo "FAIL: the installed payload differs from the build" >&2
        head -n 40 /tmp/auralis-payload.diff >&2
        echo "      full diff in /tmp/auralis-payload.diff" >&2
        return 1
    fi
    printf 'payload verified: %s files match the build\n' "$(wc -l < /tmp/auralis-payload-local.txt | tr -d ' ')"
}

echo "== target =="
$SSH "grep -m1 '\"version\"' $(q "$PLUGINS/$NAME/plugin.json") 2>/dev/null || echo '(not installed yet)'
echo \"Content files on device: \$(find $(q "$PLUGINS/$NAME/Content") -type f 2>/dev/null | wc -l)\"" 2>/dev/null || echo "(the Force is not answering at $HOST)"

# Stop before touching anything when the box is unreachable. --verify reports it from
# compare_payload instead, with the same two lines.
if [ "$verify_only" = no ] && [ "$dry" = no ] && ! $SSH true 2>/dev/null; then
    echo "FAIL: the Force is not answering at $HOST" >&2
    echo "      ssh -i $KEY root@$HOST" >&2
    exit 1
fi

if [ "$dry" = yes ]; then
    echo "== would upload =="
    du -sh "$SRC" 2>/dev/null || true
    find "$SRC" -type f | wc -l | sed 's/^/files: /'
    exit 0
fi

if [ "$verify_only" = yes ]; then
    compare_payload || exit 1
    exit 0
fi

echo "== upload =="
# Ignore both Finder's directory database and AppleDouble sidecars at the source.
# COPYFILE_DISABLE prevents bsdtar from adding resource-fork metadata while packing.
COPYFILE_DISABLE=1 tar -cf - --exclude='.DS_Store' --exclude='._*' -C build "$NAME" | $SSH "rm -rf $(q "$STAGE"); mkdir -p $(q "$STAGE"); tar -xf - -C $(q "$STAGE")"
$SSH "test -f $(q "$STAGE/$NAME/plugin.json")" || { echo "upload incomplete" >&2; exit 1; }

echo "== keep installed Content =="
$SSH "if [ -d $(q "$PLUGINS/$NAME/Content") ]; then cp -a $(q "$PLUGINS/$NAME/Content/.") $(q "$STAGE/$NAME/Content/"); fi
echo \"Content files now: \$(find $(q "$STAGE/$NAME/Content") -type f | wc -l)\""

echo "== keep runtime files =="
$SSH "for f in Favourites.json MidiLearn.json LiveGraphics.json Skin.json PresetStyles.json; do
    src=$(q "$PLUGINS/$NAME")/\$f; dst=$(q "$STAGE/$NAME")/\$f
    if [ -f \"\$src\" ]; then cp -a \"\$src\" \"\$dst\"; echo \"kept \$f\"; fi
done"

echo "== remove macOS metadata from staged package =="
$SSH "find $(q "$STAGE/$NAME") -type f \( -name '.DS_Store' -o -name '._*' \) -print -exec rm -f '{}' ';'"

echo "== swap =="
# The first install under a new name (a rename) has nothing to move aside; the
# previous folder of another name stays untouched and is not read by the Force.
$SSH "set -e
rm -rf $(q "$PLUGINS/$NAME.old")
if [ -d $(q "$PLUGINS/$NAME") ]; then mv $(q "$PLUGINS/$NAME") $(q "$PLUGINS/$NAME.old"); fi
mv $(q "$STAGE/$NAME") $(q "$PLUGINS/$NAME")
rm -rf $(q "$STAGE")
# No old copy is left in the plugin folder: the Force scans sibling folders too.
rm -rf $(q "$PLUGINS/$NAME.old")
sync
echo \"installed: \$(grep -m1 '\"version\"' $(q "$PLUGINS/$NAME/plugin.json"))\"
echo \"arm32: \$(md5sum $(q "$PLUGINS/$NAME/VST/vitaleon-arm32.so") | cut -d' ' -f1)\"
echo \"Content files: \$(find $(q "$PLUGINS/$NAME/Content") -type f | wc -l)\"
echo \"skins: \$(ls $(q "$PLUGINS/$NAME/Plugin Skins") | wc -l)\"
for f in Favourites.json MidiLearn.json LiveGraphics.json Skin.json PresetStyles.json; do if [ -f $(q "$PLUGINS/$NAME")/\$f ]; then echo \"runtime: \$f kept\"; fi; done"

echo "== verify =="
compare_payload || exit 1

if [ "$reboot" = yes ]; then
    echo "== reboot =="
    # The clock is the proof: a plugin folder found a moment after the request is the boot
    # that was already running, and a dropped connection can be a Wi-Fi hiccup. Only a
    # smaller /proc/uptime afterwards means the Force really restarted.
    before=$($SSH "cut -d. -f1 /proc/uptime" 2>/dev/null | tr -d ' ')
    case $before in
        ''|*[!0-9]*)
            echo "FAIL: cannot read the device clock - no reboot attempted" >&2
            echo "      the payload is deployed; restart the Force by hand" >&2
            exit 1 ;;
    esac
    # 0.0.21: the pause after sync is for the USB bridge, not for the Force. Several
    # deploy-sync-reboot cycles in a row once left the external drive une numerated after
    # the reboot even though the plugin folder on it was complete.
    $SSH "sync; sleep 3; reboot" 2>/dev/null || true
    echo "reboot sent (the boot was ${before}s old)"
    # A deployment is only done when the device is back on a fresh boot with this payload.
    # A warm reboot left the USB drive unpresented twice; the Force then had no plugin
    # while the script had already printed success.
    waited=0
    while :; do
        now=$($SSH "cut -d. -f1 /proc/uptime" 2>/dev/null | tr -d ' ')
        case $now in
            ''|*[!0-9]*) fresh=no ;;
            *) if [ "$now" -lt "$before" ]; then fresh=yes; else fresh=no; fi ;;
        esac
        if [ "$fresh" = yes ] && $SSH "test -f $(q "$PLUGINS/$NAME/plugin.json")" 2>/dev/null; then
            break
        fi
        if [ "$waited" -ge 240 ]; then
            echo "FAIL: no fresh boot with the plugin folder within 240 s" >&2
            echo "      re-seat the external drive or power-cycle the Force, then run: $0" >&2
            exit 1
        fi
        sleep 5
        waited=$((waited + 5))
    done
    echo "== device back after ${waited}s, boot ${now}s old, verifying again =="
    compare_payload || exit 1
fi
