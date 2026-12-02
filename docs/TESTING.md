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
store. Do not start a second enroll on an unfinished journal.

**Do not run as a test**

- `bridge-xpc-enroll-native-501.py`
- Sensor reset (did not clear `0x42`, two runs), `no_catacomb(0xffffffff)` (cleared `0x42`, two runs), `0x40` alone (status 257, state preserved), and `0x48` (cleared user 501). All four stay unused while the enrolled fingers are the specimen (`RESET_THEN_LOAD40_2026-09-07.md`, `LOAD_CATACOMB_0x40_2026-09-07.md`, `EMPTY_SEP_HALT_2026-09-25.md`, `NEXT_STEPS.md`).
- Copying `native-501.kb` onto `user.kb` (the loaded bag is the macOS-export `user.kb`; `native-501.kb` is the superseded native track)
- `t2-inventory-ro-501.sh` into the git tree (it writes DMA into logs)

## Privacy checks

```sh
tools/privacy-check.sh
enrollment_research/scripts/check-public-tree.sh
```

These must pass before a pull request. They reject tracked keybags,
Catacomb files, pcaps, canonical UUIDs, UUID prefixes, home paths, and
project hostnames outside `tools/privacy-allowlist.txt`. Placeholders
such as `<HW_UUID>` are the form that stays in the notes.
