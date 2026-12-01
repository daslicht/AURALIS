#!/bin/sh
# Deploy the built Auralis folder to an Akai Force over SSH.
#
# The plugin folder is replaced as a whole, so a stale file inside it (an old
# skin, an old .so) cannot survive an update. The previous folder is deleted
# after the swap, so the host cannot list a second, older plugin next to it.
# The exceptions are the user data
# next to the plugin: Content/ (banks, presets, samples and wavetables) and the
# runtime files Favourites.json, MidiLearn.json and Skin.json (the chosen skin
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
#              VITALEON_FORCE_DRIVE (default "/media/FORCE SSD").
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
        -h|--help) sed -n '2,20p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) echo "unknown option: $arg" >&2; exit 2 ;;
    esac
done

[ -f "$SRC/plugin.json" ] || { echo "no build at $SRC - run the SDK build first" >&2; exit 1; }
[ -f "$SRC/VST/vitaleon-arm32.so" ] || { echo "no arm32 binary in $SRC/VST" >&2; exit 1; }

SSH="ssh -i $KEY -o IdentitiesOnly=yes -o PreferredAuthentications=publickey -o PasswordAuthentication=no -o StrictHostKeyChecking=accept-new -o BatchMode=yes -o ConnectTimeout=10 root@$HOST"
q() { printf "'%s'" "$(printf '%s' "$1" | sed "s/'/'\\\\''/g")"; }

# ---- what was shipped -------------------------------------------------------
# A directory swap can hide a truncated upload or a bad write on a removable
# drive: the plugin then starts with a missing skin image or a stale binary, and
# the script would still have printed "installed". Every shipped file is hashed
# here, four thousand of them in a few seconds, and the run fails on a single
# difference instead of leaving two md5 lines for someone to compare by eye.
# Content/ is user data and is not part of the build, so it is not compared.
payload_manifest() {
    python3 - "$SRC" <<'PY'
import hashlib, pathlib, sys
root = pathlib.Path(sys.argv[1])
files = [root / 'plugin.json', root / 'version.xml']
for part in ('VST', 'Plugin Skins'):
    files += sorted((root / part).rglob('*'))
rows = [(str(p.relative_to(root)), hashlib.md5(p.read_bytes()).hexdigest()) for p in files if p.is_file()]
for name, digest in sorted(rows):
    print(f'{digest}  {name}')
PY
}
installed_manifest() {
    $SSH "cd $(q "$PLUGINS/$NAME") && find plugin.json version.xml VST $(q 'Plugin Skins') -type f -exec md5sum {} + | sort -k 2"
}
compare_payload() {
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
echo \"Content files on device: \$(find $(q "$PLUGINS/$NAME/Content") -type f 2>/dev/null | wc -l)\""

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
$SSH "for f in Favourites.json MidiLearn.json Skin.json; do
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
for f in Favourites.json MidiLearn.json Skin.json; do if [ -f $(q "$PLUGINS/$NAME")/\$f ]; then echo \"runtime: \$f kept\"; fi; done"

echo "== verify =="
compare_payload || exit 1

if [ "$reboot" = yes ]; then
    echo "== reboot =="
    # 0.0.21: the pause after sync is for the USB bridge, not for the Force. Several
    # deploy-sync-reboot cycles in a row once left the external drive une numerated after
    # the reboot even though the plugin folder on it was complete.
    $SSH "sync; sleep 3; reboot" 2>/dev/null || true
    echo "reboot sent"
    # The connection keeps answering for a moment after the request, so "reachable" alone
    # confirms nothing: a plugin folder found 15 s after "reboot sent" may be the old boot.
    # Wait for the link to drop, then for it to come back with the plugin folder - which is
    # the only proof that the drive is mounted again after the restart.
    down=0
    while $SSH "true" 2>/dev/null; do
        if [ "$down" -ge 90 ]; then
            echo "WARN: the Force never dropped the connection; the reboot did not take effect" >&2
            break
        fi
        sleep 3
        down=$((down + 3))
    done
    [ "$down" -ge 90 ] || echo "device went down after ${down}s"
    # A deployment is only done when the device is back with this payload. A warm reboot
    # left the USB drive unpresented twice; the Force then had no plugin while the script
    # had already printed success.
    waited=0
    while ! $SSH "test -f $(q "$PLUGINS/$NAME/plugin.json")" 2>/dev/null; do
        if [ "$waited" -ge 240 ]; then
            echo "FAIL: the Force did not come back with the plugin folder within 240 s" >&2
            echo "      re-seat the external drive or power-cycle the Force, then run: $0" >&2
            exit 1
        fi
        sleep 5
        waited=$((waited + 5))
    done
    echo "== device back after ${waited}s, verifying again =="
    compare_payload || exit 1
fi
