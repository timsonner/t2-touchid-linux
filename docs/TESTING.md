# Testing

## Unit tests (no hardware)

CI runs this on Python 3.12 and 3.14 for every pull request:

```sh
python -m venv .venv
.venv/bin/pip install -r requirements.txt
T2_TOUCHID_USER=test .venv/bin/python -m unittest discover -s tests -v
.venv/bin/python -m py_compile src/*.py tests/*.py experiments/mba91/*.py \
  tools/macos/capture-kit/*.py
tools/privacy-check.sh
enrollment_research/scripts/check-public-tree.sh
shellcheck install.sh uninstall.sh src/*.sh tools/*.sh tools/macos/*.sh \
  packaging/pacman-hook/t2-touchid-rebuild-modules \
  tests/test_pam_install.sh tests/test_rebuild_modules.sh \
  experiments/mba91/build-t2-sep-lab.sh
make -C src t2-aks-tool t2-pam-fingerprint-prompt
```

`tests/` is hardware-free. It covers protocol state machines, journals,
Catacomb codecs, fprintd claim/runtime, PAM assets, and fail-closed
malformed events. Enrollment protocol tests include status 80
(`operation-finished`), 60/61 (`operation-state-changed`), and the
other recovered generic ordinals.

Workflow: [`.github/workflows/ci.yml`](../.github/workflows/ci.yml).

## Live hardware (MBA91)

These talk to SEP. One numbered mutation at a time. Do not unload
`t2_sep_transport` or `applesmc`. Do not run `warm-bringup-mba91.sh`
while `user.kb` is the loaded bag.

**Match (no enroll)**

1. `t2-keybag-load.service` loaded `user.kb`.
2. Unlock both handles (`t2-keybag-unlock` or the PAM first-sudo path).
3. From the desktop session, not a root shell without a seat:

```sh
fprintd-verify -f any "$USER"
```

Expect `verify-match` for either enrolled finger. `fprintd-list` may
show only `right-index-finger`; that is a compatibility alias. Run
the same command once without touching the sensor. That window must
not print `verify-match`; expect `verify-no-match` or
`verify-unknown-error`.

After a macOS update, keybag unlock can succeed while the Linux
fingerprint list is empty. Boot macOS, unlock with Touch ID once, and
reboot to Linux. Observed 2026-11-30, bridgeOS `23P6068` to `24P6005`.

**Enroll**

Requires a hashed Catacomb backup, password-fallback acknowledgement,
and a visible terminal. After start, reboot and run
`t2-touchid-enroll verify-post-reboot` before another mutation.

If start freezes with `ENROLL_OUTCOME_UNKNOWN`, run
`t2-touchid-enroll recover-outcome`. If host and SEP identity counts
diverge, `recover-observed` persists the SEP identity into the local
store. Do not start a second enroll on an unfinished journal. A
2026-10-03 start followed that freeze-then-recover path and then
matched after a Linux reboot. A 2026-12-01 owner report, not
machine-log verified, also had a successful Linux enroll.

**Product delete of an orphaned Linux enrollment (pending)**

Not yet run live. The first product-path run, when the owner does it,
targets Shape B only: a Linux-enrolled spare that is still listed in
the live SEP inventory and no longer matches. Never a macOS-enrolled
finger. Record shapes and counts only. No identifiers.

Sudo belongs in a terminal the owner types a password into. One
numbered SEP step at a time.

1. Prerequisites. Known-good boot (the A6 reboot test passed, if that
   change is in use). A7 code installed (`DELETE_WIRE_VERSION` is 1
   under `/opt/t2-touchid/src`). Catacomb backup taken. Baseline count
   N recorded. The macOS-enrolled slot identified. Every existing
   finger verifies. If the list is empty after the 2026-11-30
   bridgeOS change, do the documented macOS Touch ID unlock and reboot
   first.
2. Enroll a spare finger from Linux (`t2-touchid-enroll start` with
   its acknowledgements). A 2026-10-03 start froze at progress 355,
   then `recover-observed` persisted the identity and both fingers
   matched after a Linux reboot
   ([`research/mba91/notes/LINUX_ENROLL_IDENTITY_2026-10-03.md`](research/mba91/notes/LINUX_ENROLL_IDENTITY_2026-10-03.md)).
   A 2026-12-01 owner report, not machine-log verified, also had a
   successful Linux enroll. Never a second start on an unfinished
   journal.
3. Verify the spare matches in Linux, and that older fingers still
   match.
4. Boot macOS once. No enroll, delete, or Catacomb copy there. Return
   to Linux.
5. Confirm the Shape B orphan: the spare is still listed in the live
   SEP inventory and no longer matches; older fingers still match. If
   instead you see Shape A (live SEP count back to N, only the local
   Catacomb still lists the spare), stop. Do not run product delete.
   Report the shape. Path L (`reconcile-external-deletion`) is a
   different command and only if the operator asks.
6. `plan-delete` on that orphan slot only, then `delete` with both
   acknowledgements. Never a macOS-enrolled finger. If the slot is
   unclear, stop. No retry on `0xe00002c2`. `recover-delete` once if
   the outcome is ambiguous, as the README already describes.
7. Verify the list, `fprintd-verify`, and `sudo` with the remaining
   fingers. Reboot. `verify-delete-post-reboot`.

Shape A is the 2026-10-04 external deletion (`64214c4`, `271d65b`).
Shape B is the 2026-12-01 owner report
([`research/mba91/notes/SEP_ORPHAN_DELETE_PURPOSE_2026-12-01.md`](research/mba91/notes/SEP_ORPHAN_DELETE_PURPOSE_2026-12-01.md)),
not machine-log verified.

**Do not run as a test**

- `t2-inventory-ro-501.sh` into the git tree (it writes DMA into logs).

Other shots, including the bag copies and the SEP commands, are in
[`research/mba91/STANDING.md`](research/mba91/STANDING.md). Do not run
`warm-bringup-mba91.sh` while `user.kb` is the loaded bag. That script
loads `native-501.kb`.

## Privacy checks

```sh
tools/privacy-check.sh
enrollment_research/scripts/check-public-tree.sh
```

These must pass before a pull request. They reject tracked keybags,
Catacomb files, pcaps, canonical UUIDs, UUID prefixes, home paths, and
project hostnames outside `tools/privacy-allowlist.txt`. Placeholders
such as `<HW_UUID>` are the form that stays in the notes.
