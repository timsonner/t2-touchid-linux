# Agent entry

Start here, then follow one path. Current narrative:
[`docs/FINDINGS.md`](docs/FINDINGS.md). Map: [`docs/README.md`](docs/README.md).

| Need | Read |
| --- | --- |
| What is proven | [`docs/FINDINGS.md`](docs/FINDINGS.md) |
| Operator standing on this Air | [`docs/research/mba91/notes/NEXT_STEPS.md`](docs/research/mba91/notes/NEXT_STEPS.md) |
| Tests | [`docs/TESTING.md`](docs/TESTING.md) |
| Enrollment protocol ledger | [`enrollment_research/PROTOCOL_LEDGER.md`](enrollment_research/PROTOCOL_LEDGER.md) |
| Lab authorization | [`docs/LAB_PROTOCOL.md`](docs/LAB_PROTOCOL.md) |
| EP7 scoreboard (history, superseded) | [`docs/RESEARCH_MBA91_AKS.md`](docs/RESEARCH_MBA91_AKS.md) |

Dated MBA91 notes under `docs/research/mba91/notes/` are the evidence
log. `docs/FINDINGS.md` is the live story.

## This Air (MacBookAir9,1)

BridgeXPC Touch ID works for Finger 1: keybag unlock, PAM, and
`verify-match` on Linux and macOS. A Linux-enrolled second finger
matched after a Linux reboot, then the next macOS boot deleted it
from SEP (`syncTemplateListForUser:`). Linux Catacomb still lists
two; `t2-touchid-enroll list` disagrees. Cross-OS persistence is
untested, not closed: the 10-04 load accepted macOS's older component
with status 0 and then removed the extra SEP identity by list
reconciliation, and the Linux component has never been presented to
macOS. History:
[`IDENTITY2_NEXT_HANDOFF_2026-10-04.md`](docs/research/mba91/notes/IDENTITY2_NEXT_HANDOFF_2026-10-04.md).
The September endpoint 7 silence was a cold-boot precondition (the SMC
boot record had not been published), not a service-level silence. With
the patched `applesmc` publishing the boot state first, endpoint 7
answers (`6f74efa`, standing block 2026-09-26 in
[`NEXT_STEPS.md`](docs/research/mba91/notes/NEXT_STEPS.md)). The
scoreboard is independent of BridgeXPC Touch ID. The sources show
capabilities `0x2`, a created and reloaded Linux bag, and later bag
loads through `t2-keybag-load.service`. They do not show that every
historical endpoint 7 attempt in the scoreboard would now succeed.

Live bag is `/var/lib/t2-touchid/user.kb` via `t2-keybag-load.service`.
`native-501.kb` stays unloaded. Both files exist because they are two
tracks. The Linux-native bag is 2026-09-20 to 2026-09-30. The macOS
export was installed 2026-10-01 to 2026-10-03 and is the track that
produced verify-match, PAM, and Linux enroll
(`EXPORT_RETURN_FINDINGS_2026-10-03.md`). September notes that say not
to use `user.kb` are superseded.

## Parked shots

These already answered. Another copy is not a new question.

- `bridge-xpc-enroll-native-501.py` (creation-reference `0x21` / `0x100`)
- Password unlock of `native-501.kb` (SEP **-5**)
- Copying `native-501.kb` onto `user.kb`
- `warm-bringup-mba91.sh` while `user.kb` is loaded
- Sensor reset (did not clear `0x42`, two runs), `no_catacomb(0xffffffff)` (cleared `0x42`, two runs), `0x40` alone (status 257, state preserved), and `0x48` (cleared user 501), while the enrolled fingers are the specimen (`RESET_THEN_LOAD40_2026-09-07.md`, `LOAD_CATACOMB_0x40_2026-09-07.md`, `EMPTY_SEP_HALT_2026-09-25.md`, `NEXT_STEPS.md`)
- Empty-SEP / macintog installer on this Air
- Unloading `t2_sep_transport` or `applesmc`
- Naming a live enroll ordinal from an unjournaled freeze
- Unlocking this Mac, or Linux, with identity 2 after the macOS boot
- Copying the Linux Catacomb onto `/Library/Catacomb`
- Copying `user.kb` or `native-501.kb` onto macOS as a restore
- `reconcile-external-deletion` unless the operator asks

Linux enroll is `t2-touchid-enroll` (password-bound policy 1007) and
needs exactly one hashed Catacomb backup. One numbered T2/SEP step at
a time. Confirm before the next.

## Privacy and git

Do not commit keybags, Catacomb archives, mutation journals, inventory
json/log/REPORT files, identity UUIDs, keybag handles, DMA addresses,
or biometric payloads. Run `tools/privacy-check.sh` before a push.

Author commits as Tim Sonner
`<66705347+timsonner@users.noreply.github.com>`. Do not set git
config. Push as user `tim`. Do not force-push.
