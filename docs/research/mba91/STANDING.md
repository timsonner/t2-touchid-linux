# Standing: MacBookAir9,1

Written 2026-12-02 against `79e283b` on `research/mba91-aks-ep7`
(the reorg tip these claims were checked against). Narrative:
[`../../FINDINGS.md`](../../FINDINGS.md). Dates:
[`TIMELINE.md`](TIMELINE.md). Evidence notes stay under `notes/`.

## What works now

- Keybag unlock of the macOS-export `/var/lib/t2-touchid/user.kb` through `t2-keybag-load.service`, both handles, then `fprintd-verify` match and PAM fingerprint sudo ([`../../FINDINGS.md`](../../FINDINGS.md) path that worked, item 1; [`notes/EXPORT_RETURN_FINDINGS_2026-10-03.md`](notes/EXPORT_RETURN_FINDINGS_2026-10-03.md)).
- `verify-match` through `fprintd` for the macOS finger and, after the Linux enroll reboot, for the Linux-enrolled finger (`fprintd-verify -f any`). FINDINGS does not state a separate Omarchy lock-screen result for this Air. Lock-screen Touch ID in the proven-machines table is the MacBookPro15,2 row.
- Linux enroll of a second finger. Status 80 is handled (`ddfcdf6`) and that start reached progress 355, then froze. The other generic ordinals are taught (`0b81657`) and that live enroll has not been re-run ([`../../FINDINGS.md`](../../FINDINGS.md) items 6 to 8, [`notes/LINUX_ENROLL_IDENTITY_2026-10-03.md`](notes/LINUX_ENROLL_IDENTITY_2026-10-03.md)).
- Endpoint 7 answers after the SMC boot-state publication (`6f74efa`, [`notes/NEXT_STEPS.md`](notes/NEXT_STEPS.md) 2026-09-26). Capabilities `0x2`, a created and reloaded Linux bag, and later bag loads. Not every historical scoreboard attempt is shown to succeed.
- The pacman hook rebuilds the out-of-tree modules after a kernel upgrade and does not unload a resident copy (`92c4db0`, [`../../../README.md`](../../../README.md)).

## What is blocked or unproven

- Cross-OS persistence of a Linux-enrolled identity. Closed in `0323d51` and reopened 23 minutes later in `f4c6a57`. The Linux component has not been presented to macOS ([`notes/IDENTITY2_NEXT_HANDOFF_2026-10-04.md`](notes/IDENTITY2_NEXT_HANDOFF_2026-10-04.md)).
- Product delete path sends version 1 since A7; product-path live test pending. Research probe confirmed version 1 (`88c7070`). D1 showed this build refuses version 0 (`4582f0c`). Needs hardware.
- macOS removes a Linux-enrolled identity on its next boot (`64214c4`, `271d65b`). Finger 1 remains.
- Behavior after the bridgeOS update, beyond the 2026-11-30 observation that the fingerprint list was empty until one macOS Touch ID unlock and a reboot ([`../../TESTING.md`](../../TESTING.md)). Not stated as the current bridgeOS.
- Native-bag password unlock. [`notes/NEXT_STEPS.md`](notes/NEXT_STEPS.md) says SEP -5 on 2026-09-20 and 2026-10-01. [`notes/NATIVE_PASSWORD_HUNT_2026-09-20.md`](notes/NATIVE_PASSWORD_HUNT_2026-09-20.md) records `EREMOTEIO` and does not print -5. `native-501.kb` stays unloaded.
- Enroll status 1 on an empty user (`bridge-xpc-enroll-native-501.py`, [`notes/STATUS1_DIAG_2026-09-30.md`](notes/STATUS1_DIAG_2026-09-30.md)). The 2026-09-13 token-free start returned -3 ([`notes/NEXT_STEPS.md`](notes/NEXT_STEPS.md)). Neither has a fix.

## Open questions

The September "Open items" block in [`notes/NEXT_STEPS.md`](notes/NEXT_STEPS.md) is a dated log. Later milestones closed match, opcode 74, and the boot-state publication. Still open:

- Path L, only if the operator asks: `reconcile-external-deletion` drops the stale local identity 2 and sends no SEP mutation ([`notes/IDENTITY2_NEXT_HANDOFF_2026-10-04.md`](notes/IDENTITY2_NEXT_HANDOFF_2026-10-04.md)).
- Path M, cross-OS replay. Needs hardware. Runbook [`../../CATACOMB_REPLAY_MBA91.md`](../../CATACOMB_REPLAY_MBA91.md). Reopened `f4c6a57`.
- One enroll with the generic-state patch, to see whether the host Catacomb persists without `recover-observed`. Needs hardware. It mints a new identity, and the next macOS boot deletes a Linux-only SEP identity unless Path M has passed ([`../../FINDINGS.md`](../../FINDINGS.md)).
- Product delete sends version 1 since A7; product-path live test pending. Needs hardware. Research path already confirmed.
- Native `fprintd` enrollment and deletion exposure. Not exposed ([`../../FINDINGS.md`](../../FINDINGS.md)).
- Multi-user mapped accounts. No live multi-user operation ([`../../../README.md`](../../../README.md) status table).
- `deep` sleep. T2 communication dies until reboot. Use `s2idle` ([`../../FINDINGS.md`](../../FINDINGS.md)).
- Endpoint 7 first transaction: answered by `6f74efa`. Not an open mute. The historical readings still conflict; see [`../../RESEARCH_MBA91_AKS.md`](../../RESEARCH_MBA91_AKS.md).

## Do not run

Canonical list. One reason and one citation each. The enrolled fingers are the specimen.

- `bridge-xpc-enroll-native-501.py`: creation-reference `0x21` / `0x100` then status 1 on an empty user ([`notes/STATUS1_DIAG_2026-09-30.md`](notes/STATUS1_DIAG_2026-09-30.md)).
- Password unlock of `native-501.kb`: failed, file stays unloaded. `user.kb` unlock returned 0 ([`notes/NEXT_STEPS.md`](notes/NEXT_STEPS.md)).
- Copying `native-501.kb` onto `user.kb`: two tracks. The loaded bag is the macOS export ([`notes/EXPORT_RETURN_FINDINGS_2026-10-03.md`](notes/EXPORT_RETURN_FINDINGS_2026-10-03.md)).
- `experiments/mba91/warm-bringup-mba91.sh` while `user.kb` is loaded: that script loads `native-501.kb` on the superseded track (script header, [`../../../AGENTS.md`](../../../AGENTS.md)).
- Sensor reset: did not clear `0x42`, two runs ([`notes/RESET_THEN_LOAD40_2026-09-07.md`](notes/RESET_THEN_LOAD40_2026-09-07.md), [`notes/NEXT_STEPS.md`](notes/NEXT_STEPS.md)).
- `no_catacomb(0xffffffff)`: cleared `0x42`, two runs. The 09-07 note also allows that the failed `0x40` contributed (same notes).
- `0x40` alone: status 257, state preserved ([`notes/LOAD_CATACOMB_0x40_2026-09-07.md`](notes/LOAD_CATACOMB_0x40_2026-09-07.md)).
- `0x48`: cleared user 501 (`0x42` 2 to 0, macOS bag still installed) ([`notes/EMPTY_SEP_HALT_2026-09-25.md`](notes/EMPTY_SEP_HALT_2026-09-25.md)).
- Empty-SEP / macintog installer on this Air: refuses while a fingerprint authority exists. Proven on MacBookPro16,1, not this Air ([`../../FINDINGS.md`](../../FINDINGS.md)).
- Unloading `t2_sep_transport` or `applesmc`: the boot-state publication and the transport stay loaded ([`../../../packaging/applesmc-t2-sep-boot/README.md`](../../../packaging/applesmc-t2-sep-boot/README.md)).
- Naming the post-355 freeze from the unjournaled 2026-10-03 log: the generic ordinals come from the 24G830 selectors ([`notes/NEXT_STEPS.md`](notes/NEXT_STEPS.md)).
- Mapping 60 or 61 onto `operation-finished`, or 61 onto status 64: 60 and 61 stay running, 61 is not 64 ([`../../FINDINGS.md`](../../FINDINGS.md)).
- Unlocking this Mac, or Linux, with identity 2 after the macOS boot: SEP no longer holds it ([`notes/MACOS_IDENTITY2_LINUX_CONFIRM_2026-10-04.md`](notes/MACOS_IDENTITY2_LINUX_CONFIRM_2026-10-04.md)).
- Copying the Linux Catacomb onto `/Library/Catacomb`, except the M2 replay in [`../../CATACOMB_REPLAY_MBA91.md`](../../CATACOMB_REPLAY_MBA91.md) after M1 passes and the operator approves it. Untested, not closed ([`../../FINDINGS.md`](../../FINDINGS.md)).
- Copying `user.kb` or `native-501.kb` onto macOS as a restore: Linux already uses the macOS `user.kb` ([`notes/NEXT_STEPS.md`](notes/NEXT_STEPS.md)).
- Enrolling the Linux finger in System Settings as a debug step: that would be a new macOS identity ([`notes/MACOS_IDENTITY2_UNLOCK_2026-10-04.md`](notes/MACOS_IDENTITY2_UNLOCK_2026-10-04.md)).
- `reconcile-external-deletion` unless the operator asks ([`notes/IDENTITY2_NEXT_HANDOFF_2026-10-04.md`](notes/IDENTITY2_NEXT_HANDOFF_2026-10-04.md)).
- Opcode 74 as a match path: closed matrix ([`notes/SESSION74_VERDICT_2026-09-17.md`](notes/SESSION74_VERDICT_2026-09-17.md)).
- `fprintd-enroll` / `fprintd-delete` on this Air: the daemon is verify-only ([`notes/MBA91_DAEMON_BRINGUP_2026-09-20.md`](notes/MBA91_DAEMON_BRINGUP_2026-09-20.md)).
- `t2-inventory-ro-501.sh` into the git tree: it writes DMA into logs ([`../../TESTING.md`](../../TESTING.md)).
- `deep` sleep: T2 communication dies until reboot ([`../../FINDINGS.md`](../../FINDINGS.md)).

## Regressions to watch

- A kernel upgrade can drop the out-of-tree modules (2026-09-30, [`../../../tools/AGENT_STATUS_2026-09-30.md`](../../../tools/AGENT_STATUS_2026-09-30.md)). Mitigation: the pacman hook rebuilds them and does not unload a resident copy (`92c4db0`). A hook warning about missing headers means that kernel was not rebuilt.
- A bridgeOS update can leave keybag unlock working and the Linux fingerprint list empty (observed 2026-11-30, `23P6068` to `24P6005`). Mitigation: boot macOS, unlock with Touch ID once, reboot to Linux ([`../../TESTING.md`](../../TESTING.md)).
- A macOS boot can delete a Linux-enrolled SEP identity that is missing from `/Library/Catacomb` (`64214c4`, `271d65b`). Mitigation: do not expect that identity to survive. Path L only if the operator asks. Path M is still untested.

## Next cleanup

Not in this PR:

- Splitting [`notes/NEXT_STEPS.md`](notes/NEXT_STEPS.md) into a live standing page and a dated archive. This file is the live page. The note stays the log.
- The prior-standing blocks in `NEXT_STEPS.md` versus `tools/NEXT_STEPS_STANDING_2026-09-30.md`, and the other 2026-09-30 files under `tools/`.
- Collapsing the repeated inventory summaries.
- The delete bridge sends version 1 since A7; product-path live test pending. Needs hardware.
- Module parameter defaults, and any upstream PR.
