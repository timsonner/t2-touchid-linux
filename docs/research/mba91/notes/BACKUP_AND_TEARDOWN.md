# MBA91 backup + teardown (verified 2026-09-06)

Paths below use `$HOME` / `~` so any macOS or Linux username works. Set `KIT` to your local copy of `tools/macos/capture-kit` (or leave the default under `$HOME/Downloads/...`). LaunchDaemon label `com.timsonner.t2-aks-boot-capture` is a reverse-DNS id, not a home path.

After cold-boot capture → enroll → lock-screen unlock, back up artifacts
**before** uninstalling the LaunchDaemon / removing `PRIVATE_DATA`.

Sensitive: keybags + catacomb. Keep off git/iCloud. Prefer USB + `$T2_PRIVATE_DIR`.

## What to back up

| Artifact | Source | Notes |
| --- | --- | --- |
| Capture logs | `/var/log/t2-aks-capture/` and/or `$T2_PRIVATE_DIR/t2-aks-capture/` | Cold-boot `*.logstream.log`, logshow backfill, Mesa notes |
| Catacomb | `/Library/Catacomb/<UUID>/` | On this Air: `<HW_UUID>/` — `master.cat`, `user_000001f5.cat` (uid 501), `biolockout.cat` |
| Keybags | `macos-export-keybags.sh` output | Script may write `/private/tmp/t2-keybags.tar.gz` even if you pass a path — copy onto USB yourself |
| ESP FDR | `disk0s1` | **N/A on this wiped Air** — path absent; skip |

## USB backup (as-run)

USB volume was `/Volumes/NO NAME` (msdos). Destination used:

`/Volumes/NO NAME/mba91-backup-20260906/`

```bash
USB="/Volumes/NO NAME"
DEST="$USB/mba91-backup-$(date +%Y%m%d)"
CAT="/Library/Catacomb/<HW_UUID>"

mkdir -p "$DEST/t2-aks-capture" "$DEST/catacomb" "$DEST/keybags"

# 1) capture logs (from Private copy preferred)
rsync -a $T2_PRIVATE_DIR/t2-aks-capture/ "$DEST/t2-aks-capture/"

# 2) catacomb UUID tree
rsync -a "$CAT/" "$DEST/catacomb/<HW_UUID>/"

# 3) keybags — export then copy (script often ignores DEST and writes /tmp)
cd /tmp
curl -fsSL -o macos-export-keybags.sh \
  https://raw.githubusercontent.com/timsonner/t2-touchid-linux/research/mba91-aks-ep7/tools/macos/macos-export-keybags.sh
chmod +x macos-export-keybags.sh
sudo ./macos-export-keybags.sh "$DEST/keybags"

# if archive is in /tmp instead:
sudo mkdir -p "$DEST/keybags"
sudo cp -p /private/tmp/t2-keybags.tar.gz "$DEST/keybags/t2-keybags.tar.gz"
sudo chown "$(whoami)" "$DEST/keybags/t2-keybags.tar.gz"
chmod 600 "$DEST/keybags/t2-keybags.tar.gz"

# optional Private mirror
mkdir -p $T2_PRIVATE_DIR/t2-keybags
cp -p "$DEST/keybags/t2-keybags.tar.gz" $T2_PRIVATE_DIR/t2-keybags/t2-keybags-$(date +%Y%m%d).tar.gz
chmod 600 $T2_PRIVATE_DIR/t2-keybags/t2-keybags-*.tar.gz

# 4) quick verify
ls -lh "$DEST/keybags/t2-keybags.tar.gz"
tar -tzf "$DEST/keybags/t2-keybags.tar.gz" | head
du -sh "$DEST" "$DEST"/*
```

Verified layout (~11 MB capture + small catacomb/keybags):

```text
mba91-backup-20260906/
  MANIFEST.txt
  t2-aks-capture/          # logstream, logshow, notes
  catacomb/<UUID>/         # master.cat, user_*.cat, biolockout.cat
  keybags/t2-keybags.tar.gz
```

As-run private mirror that day:
`$T2_PRIVATE_DIR/t2-keybags/t2-keybags-20260906.tar.gz`
(`VERIFIED_SESSION_2026-09-06.md`).

`CHECKLIST.md` ejected `"$USB"` after setting that variable to the
volume path. The as-run block above ejects `"/Volumes/NO NAME"`. Same
volume when `USB` is that path. This file keeps the as-run line.

## Teardown / uninstall

Only after USB verify (and Private copies if you want):

```bash
diskutil eject "/Volumes/NO NAME"

cd "${KIT:-$HOME/Downloads/capture-kit}"   # set KIT to your kit checkout
sudo ./uninstall.sh
# optional: sudo ./uninstall.sh --wipe-logs

# System Settings → General → Device Management
#   remove "Enable Unified Log Private Data (T2 research)"

sudo rm -f /tmp/t2-keybags.tar.gz /private/tmp/t2-keybags.tar.gz
sudo log config --status   # PRIVATE_DATA should be gone
```

The as-run block above already comments `--wipe-logs`. The capture-kit
README also names an optional System plist fallback cleanup, which the
as-run block does not:

```bash
sudo rm -f /Library/Preferences/Logging/com.apple.system.logging.plist
```

Confirm daemon is gone:

```bash
launchctl print system/com.timsonner.t2-aks-boot-capture 2>&1 | head
# expect not found / not loaded
```

## After teardown

- As of this teardown note, bags alone had not brought up Linux endpoint 7.
  That park is over: endpoint 7 is loaded under Track A. Live orders are
  `NEXT_STEPS.md`.
- The lab choice in this note (dual-boot Omarchy, or keep mining on macOS)
  is the 2026-09 choice and is already done.
