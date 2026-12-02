# MacBookAir9,1 testing timeline

Dates come from note file names and from `git log` author dates
(America/Boise). The dated notes under `notes/` are the evidence.
This page is the index of those dates, not a new measurement.

Evidence in this repo for Touch ID is MacBookAir9,1 (this work).
Upstream-proven machines listed in [`../../FINDINGS.md`](../../FINDINGS.md)
are MacBookPro16,2 and MacBookPro15,2. This timeline does not claim
results on other models. FINDINGS also records that an empty-SEP
installer was proven on MacBookPro16,1, not on this Air.

| Date | Kind | What happened | Evidence |
| --- | --- | --- | --- |
| 2026-09-03 to 2026-09-04 | blocker | Linux AKS endpoint 7 matrix: silent under the documented and bent-exact framings, and parked as a negative scoreboard. [`PARKED_2026-09-08.md`](notes/PARKED_2026-09-08.md) is the separate authorization park of the probe trail, later lifted. | [`../../RESEARCH_MBA91_AKS.md`](../../RESEARCH_MBA91_AKS.md), [`notes/PARKED_2026-09-08.md`](notes/PARKED_2026-09-08.md) |
| 2026-09-06 | milestone | macOS capture verified end to end: cold boot, enroll, lock-screen unlock. | [`notes/VERIFIED_SESSION_2026-09-06.md`](notes/VERIFIED_SESSION_2026-09-06.md) |
| 2026-09-07 | blocker | `0x40` Catacomb load returns 257, with or without a reset preflight. Reset alone did not clear `0x42`. `no_catacomb(0xffffffff)` left the count at 0. The 09-07 note also allows that the failed load contributed. No separate 2026-09-08 measurement of this result is in those notes. | [`notes/LOAD_CATACOMB_0x40_2026-09-07.md`](notes/LOAD_CATACOMB_0x40_2026-09-07.md), [`notes/RESET_THEN_LOAD40_2026-09-07.md`](notes/RESET_THEN_LOAD40_2026-09-07.md) |
| 2026-09-13 to 2026-09-17 | blocker | Opcode-74 session matrix closed: dispatch refuses, including under policy-1007 auth. | [`notes/SESSION74_VERDICT_2026-09-17.md`](notes/SESSION74_VERDICT_2026-09-17.md) |
| 2026-09-20 | milestone | First credential-set match on this Air. Sudo via Touch ID. Verify-only daemon. Linux-native enroll opens and verifies. | `f18895d`, [`notes/MATCH_F1_VERDICT_2026-09-20.md`](notes/MATCH_F1_VERDICT_2026-09-20.md), `dbd7c63`, `311d274`, `10d4073` |
| 2026-09-20 | blocker | Delete with wire version 0 refused (`0xe00002c2`, state unchanged). Delete with wire version 1 confirmed (dispatch 0, identities 3 to 2). Native keybag creation returned status 0. Password unlock of the native bag: [`notes/NATIVE_PASSWORD_HUNT_2026-09-20.md`](notes/NATIVE_PASSWORD_HUNT_2026-09-20.md) records `EREMOTEIO` and does not print SEP -5. [`notes/NEXT_STEPS.md`](notes/NEXT_STEPS.md) states SEP -5 on this date and again on 2026-10-01. Those two sources conflict on whether the 09-20 note itself printed -5. | `4582f0c`, [`notes/DELETE_D1_VERDICT_2026-09-20.md`](notes/DELETE_D1_VERDICT_2026-09-20.md), `88c7070`, [`notes/DELETE_D2_VERDICT_2026-09-20.md`](notes/DELETE_D2_VERDICT_2026-09-20.md), [`notes/CREATE_C1_VERDICT_2026-09-20.md`](notes/CREATE_C1_VERDICT_2026-09-20.md) |
| 2026-09-24 to 2026-09-25 | blocker | Scratch create did not run: endpoint 7 was not answering on that boot (before the 09-26 publication). The scratch bag then would not reload (SEP -9). A new bag installed as `-501`, plus a Catacomb save, still left enroll at status 22. | [`notes/SCRATCH_CREATE_HALT_2026-09-24.md`](notes/SCRATCH_CREATE_HALT_2026-09-24.md), [`notes/SCRATCH_RELOAD_HALT_2026-09-25.md`](notes/SCRATCH_RELOAD_HALT_2026-09-25.md), [`notes/NEW_BAG_501_VERDICT_2026-09-25.md`](notes/NEW_BAG_501_VERDICT_2026-09-25.md) |
| 2026-09-25 | change | Whole-user `0x48` for user 501 cleared that user (`0x42` 2 to 0, user no longer listed, macOS bag still installed). | [`notes/EMPTY_SEP_HALT_2026-09-25.md`](notes/EMPTY_SEP_HALT_2026-09-25.md) |
| 2026-09-26 | milestone | Endpoint 7 answers after the SMC boot-state publication. This reverses the September cold-boot silence for the live state. This branch also merged upstream main the same morning, keeping the MBA91 modprobe pins. | `6f74efa`, `198dfd7`, [`notes/NEXT_STEPS.md`](notes/NEXT_STEPS.md) standing block 2026-09-26 |
| 2026-09-30 | regression | Kernel upgrade dropped the modules. A rebuild restored them on kernel `7.2.7-arch1-Watanare-T2-2-t2`. Later fixed for kernel upgrades by the pacman hook in `92c4db0` (2026-12-01). This row does not state a kernel after 7.2.7. | [`../../../tools/AGENT_STATUS_2026-09-30.md`](../../../tools/AGENT_STATUS_2026-09-30.md) |
| 2026-10-01 to 2026-10-03 | milestone | macOS export installed on Linux. `user.kb` loaded. Verify-match works. `native-501.kb` was not copied onto it. | [`notes/MACOS_EXPORT_HANDOFF_2026-10-01.md`](notes/MACOS_EXPORT_HANDOFF_2026-10-01.md), [`notes/EXPORT_RETURN_FINDINGS_2026-10-03.md`](notes/EXPORT_RETURN_FINDINGS_2026-10-03.md) |
| 2026-10-03 to 2026-10-04 | change | Enrollment status 80 freeze, handled in `ddfcdf6` (2026-10-03 23:51). Generic state statuses in `0b81657` (2026-10-04 00:26). The generic-state live enroll has not been re-run. | [`notes/STATUS80_SELECTOR_2026-10-03.md`](notes/STATUS80_SELECTOR_2026-10-03.md), [`../../FINDINGS.md`](../../FINDINGS.md) |
| 2026-10-03 to 2026-10-04 | milestone | Second finger enrolled from Linux and verified after a Linux reboot. | [`notes/LINUX_ENROLL_IDENTITY_2026-10-03.md`](notes/LINUX_ENROLL_IDENTITY_2026-10-03.md) |
| 2026-10-04 | regression | Shape A: a following macOS boot removed that Linux-enrolled SEP identity. Linux still listed two. This is an external deletion, not the delete command. | `64214c4`, `271d65b`, [`notes/MACOS_IDENTITY2_UNLOCK_2026-10-04.md`](notes/MACOS_IDENTITY2_UNLOCK_2026-10-04.md), [`notes/MACOS_IDENTITY2_LINUX_CONFIRM_2026-10-04.md`](notes/MACOS_IDENTITY2_LINUX_CONFIRM_2026-10-04.md) |
| 2026-10-24 | reversal | Cross-OS persistence closed at 13:58 (`0323d51`) and reopened at 14:22, 23 minutes later (`f4c6a57`). The load of an older component had succeeded. | `0323d51`, `f4c6a57`, [`notes/IDENTITY2_NEXT_HANDOFF_2026-10-04.md`](notes/IDENTITY2_NEXT_HANDOFF_2026-10-04.md) |
| 2026-10-27 | change | Fail-closed match fix: a UUID in the match body is not a verify-match. | `11705d1`, [`../../FINDINGS.md`](../../FINDINGS.md) |
| 2026-11-30 | regression | bridgeOS `23P6068` to `24P6005` left the Linux fingerprint list empty after keybag unlock. Booting macOS, unlocking with Touch ID once, and rebooting restored it. Observed, not stated here as the machine's current bridgeOS. | [`../../TESTING.md`](../../TESTING.md), [`../../../README.md`](../../../README.md) |
| 2026-12-01 | change | Pacman hook and greetd-safe PAM fix (`92c4db0`, PR #2). Privacy scrub (`ddb8eb3`, PR #3). Notes reorg (`79e283b`, PR #4). | `92c4db0`, `ddb8eb3`, `79e283b` |
| 2026-12-01 | change | Product path sends wire version 1 (`2bba85d`, PR #6). Product-path live test pending. | `2bba85d` |
| 2026-12-01 | observation | Owner report, not machine-log verified: a Linux-enrolled finger can remain in SEP after a macOS boot or firmware event, stop matching, and product delete is for cleaning that dead slot, not for normal use. This is Shape B. It does not replace Shape A. | [`notes/SEP_ORPHAN_DELETE_PURPOSE_2026-12-01.md`](notes/SEP_ORPHAN_DELETE_PURPOSE_2026-12-01.md) |

## Regressions and blockers at a glance

- Endpoint 7 cold-boot silence, reversed for the live state on 2026-09-26: rows 2026-09-03 and 2026-09-26.
- `0x40` status 257, and the commands that did clear a count: row 2026-09-07 and row 2026-09-25.
- Opcode 74 closed: row 2026-09-13 to 2026-09-17.
- Native-bag password unlock failed: row 2026-09-20.
- Enroll status 22 on a scratch or new bag: row 2026-09-24 to 2026-09-25.
- Kernel upgrade dropped modules: row 2026-09-30, mitigation in the 2026-12-01 row.
- macOS boot removed a Linux-enrolled identity (Shape A): row 2026-10-04.
- A macOS boot has two recorded shapes (A removed the SEP identity, B may leave a dead SEP slot): rows 2026-10-04 and 2026-12-01. Shape B is owner-reported, not machine-log verified.
- Cross-OS persistence reopened: row 2026-10-24.
- bridgeOS update emptied the Linux fingerprint list: row 2026-11-30.
