# Findings

Last updated 2026-12-02 (owner-reported SEP-orphan purpose of product
delete; not a new machine log). Branch `research/mba91-aks-ep7`.

This is the current narrative for humans and agents. The protocol ledger
is [`enrollment_research/PROTOCOL_LEDGER.md`](../enrollment_research/PROTOCOL_LEDGER.md).
Dated MBA91 session notes are under
[`docs/research/mba91/notes/`](research/mba91/notes/).
Where things stand is
[`STANDING.md`](research/mba91/STANDING.md). The dated operator log is
[`NEXT_STEPS.md`](research/mba91/notes/NEXT_STEPS.md).

No identity UUIDs, keybag handles, DMA addresses, or biometric payloads
belong in this file.

## Match verdict

`verify-match` requires a length-checked match result whose leading
20-byte record is an enrolled identity. Signed user ID -1 is an
explicit no-match. A 16-byte UUID anywhere else in the body, including
the 3268-byte version-2 result seen with no finger on the sensor, is
not a match. Summaries that only claim `matched` without that
structure fail closed as unknown.

## What this software is

Experimental, fail-closed Touch ID for Intel T2 Macs. It talks to
bridgeOS BiometricKit over BridgeXPC and exposes a verification-only
`fprintd` facade for PAM. Enrollment is a separate root-only CLI
(`t2-touchid-enroll`), not `fprintd-enroll`.

macOS remains the recovery environment and the source of the keybag and
Catacomb export.

## Proven machines

| Machine | bridgeOS | What is proven |
| --- | --- | --- |
| MacBookPro16,2 | 23P1072 | Full research: verify, Linux enroll, rename, post-reboot proof, PAM |
| MacBookPro15,2 | 23P350 | Authentication path only (network, keybag, sudo/lock Touch ID) |
| MacBookAir9,1 | 23P6068 / 23.16.16068, BridgeXPC 39, observed | Keybag unlock, PAM, Linux enroll of a second finger, both fingers `verify-match` after a Linux reboot. A following macOS boot deletes that second SEP identity (Shape A). A 2026-12-01 owner report, not machine-log verified, describes a different shape: the identity remains in SEP and no longer matches (`research/mba91/notes/SEP_ORPHAN_DELETE_PURPOSE_2026-12-01.md`). Observed 2026-11-30: after bridgeOS went `23P6068` to `24P6005`, keybag unlock still worked and the Linux fingerprint list was empty; booting macOS, unlocking with Touch ID once, and rebooting restored it (`docs/TESTING.md` "Observed 2026-11-30", `README.md`). This row does not say the machine is currently on the newer bridgeOS. |

Touch ID on this Air uses BridgeXPC. The September endpoint 7 silence
was a cold-boot precondition (the SMC boot record had not been
published), not a service-level silence. With the patched `applesmc`
publishing the boot state first, endpoint 7 answers (`6f74efa`,
`NEXT_STEPS.md` standing block 2026-09-26). The historical scoreboard
is [`RESEARCH_MBA91_AKS.md`](RESEARCH_MBA91_AKS.md). The sources show
capabilities `0x2`, a created and reloaded Linux bag, and later bag
loads. They do not show that every historical scoreboard attempt would
now succeed.

## MBA91 path that worked (2026-10-03 / 2026-10-04)

1. Export macOS `user.kb` and Catacomb. Install `user.kb` at
   `/var/lib/t2-touchid/user.kb`. Provision the Catacomb. Load with
   `t2-keybag-load.service`. Unlock both handles. `fprintd-verify`
   matched the macOS finger. PAM fingerprint sudo worked.
2. Linux-owned `native-501.kb` stays unloaded. Password unlock of that
   file returned SEP **-5**. Do not copy it onto `user.kb`. Both bags
   exist because they are two dated tracks: the Linux-native bag
   (2026-09-20 to 2026-09-30) and the macOS export installed 2026-10-01
   to 2026-10-03, which is the track that produced verify-match, PAM,
   and Linux enroll (`EXPORT_RETURN_FINDINGS_2026-10-03.md`). September
   notes that say not to use `user.kb` are superseded.
3. `bridge-xpc-enroll-native-501.py` (creation-reference `0x21` option
   `0x100`) returned status **1** on an empty inventory. That script
   stays parked (`STATUS1_DIAG_2026-09-30.md`).
4. First `t2-touchid-enroll start` accepted the macOS password, start
   status 0, then froze on BiometricKit status **80** before a finger
   prompt. `recover-outcome` found no identity delta.
5. macOS 15.7.9 build 24G830 disassembly: ordinal 80 is
   `operationEndsWithReason:` reason 2, `_state` 4, no `enrollContinue`.
   Linux patch `ddfcdf6` taught `operation-finished`.
6. Second start sent `enrollContinue` through progress 70, 160, 220,
   275, 339, 341, 345, **355**. Then a protocol freeze. The next ordinal
   was not journaled. The SEP had **2** identities; the host Catacomb
   still had 1. `recover-observed` persisted the new one.
7. After reboot, `verify-post-reboot` returned identity count 2.
   `fprintd-verify -f any` matched the macOS index finger, then the
   Linux-enrolled finger.
8. The remaining generic ordinals from the same 24G830 walk are taught
   (`0b81657`): 60 and 61 stay running (`operation-state-changed`);
   51, 58, 62, 65, 80, 99, 502 finish like 80. Journals record the
   event ordinal. That later enroll, the one that would use the
   generic-state patch after `0b81657`, has not been re-run. Items 6
   and 7 already record that the 2026-10-03 start enrolled and then
   matched.
9. Booting this Mac after the Linux enroll, `biometrickitd` loaded
   the one-finger `/Library/Catacomb` and
   `syncTemplateListForUser:` removed the extra SEP identity because
   it was not in biometrickitd. `bioutil` showed one template for uid
   501. The Linux finger does not unlock macOS. Finger 1 still does.
   The Linux Catacomb still holds two identities. Write-up:
   `MACOS_IDENTITY2_UNLOCK_2026-10-04.md`.
10. The next Omarchy boot loaded `user.kb` and unlocked both handles.
    Finger 1 still matched. Identity 2 failed. `t2-touchid-enroll list`
    exited 2: local and live inventories disagree. Linux did not put
    identity 2 back on SEP. Write-up:
    `MACOS_IDENTITY2_LINUX_CONFIRM_2026-10-04.md`. Next:
    `IDENTITY2_NEXT_HANDOFF_2026-10-04.md`.

A 2026-12-01 owner report, not machine-log verified, records a later
successful Linux enrollment on this Air. It is not a second dated
hardware note. See `SEP_ORPHAN_DELETE_PURPOSE_2026-12-01.md`.

Write-ups: `LINUX_ENROLL_IDENTITY_2026-10-03.md`,
`MACOS_IDENTITY2_UNLOCK_2026-10-04.md`,
`MACOS_IDENTITY2_LINUX_CONFIRM_2026-10-04.md`,
`IDENTITY2_NEXT_HANDOFF_2026-10-04.md`,
`GENERIC_STATE_LINUX_PATCH_2026-10-04.md`,
`STATUS80_SELECTOR_2026-10-03.md`,
`GENERIC_STATE_SELECTORS_2026-10-03.md`,
`BIOMETRICKIT_STATUS_TECHNIQUE_2026-10-03.md`,
`SEP_ORPHAN_DELETE_PURPOSE_2026-12-01.md`.

## What does not work (do not retry as a new question)

The canonical do-not-run list is
[`research/mba91/STANDING.md`](research/mba91/STANDING.md). This table
keeps the evidence rows.

| Halt | Evidence |
| --- | --- |
| Enroll with no Catacomb | `t2-touchid-enroll` requires exactly one hashed backup and a local store. Status 22 / empty inventory was closed by a macOS first finger, not a Linux bootstrap. |
| macintog/t2touch empty-SEP installer on this Air | Refuses while a fingerprint authority exists. Proven on MacBookPro16,1, not this Air. |
| `native-501.kb` unlock | SEP **-5** |
| Creation-reference enroll | status **1** |
| AKS endpoint 7 on this Air | September silence was a cold-boot precondition. After the boot-state publication, endpoint 7 answers (`6f74efa`). Touch ID match is BridgeXPC. Not a claim that every historical scoreboard attempt would now succeed. |
| `fprintd-enroll` / `fprintd-delete` | not exposed |
| `warm-bringup-mba91.sh` while `user.kb` is loaded | that script targets the superseded native-bag track and loads `native-501.kb` |
| Sensor reset | did not clear `0x42` (count stayed 1) on 2026-09-07 and again on 2026-09-13 (`RESET_THEN_LOAD40_2026-09-07.md`, `NEXT_STEPS.md`) |
| `no_catacomb(0xffffffff)` | cleared `0x42` (1 to 0) on 2026-09-07 and on 2026-09-13. The 2026-09-07 note also says the failed `0x40` that followed may have contributed (`RESET_THEN_LOAD40_2026-09-07.md`, `NEXT_STEPS.md`) |
| `0x40` alone | status 257, snapshots unchanged, state preserved (`LOAD_CATACOMB_0x40_2026-09-07.md`; 2026-09-13 no-reset re-run 257/257 in `NEXT_STEPS.md`) |
| `0x48` for user 501 | cleared that user: `0x42` 2 to 0, user no longer listed, macOS bag still installed (`EMPTY_SEP_HALT_2026-09-25.md`) |
| Opcode 74 as a match path | closed matrix |
| `deep` sleep | T2 communication dies until reboot; use `s2idle` |
| Single-identity deletion | research probe `experiments/mba91/bridge-xpc-delete-d1.py` wire version 1 confirmed on this Air (`88c7070`, `DELETE_D2_VERDICT_2026-09-20.md`: dispatch 0, identities 3 to 2, survivors exact). Wire version 0 refused `0xe00002c2`, state unchanged (`4582f0c`, `DELETE_D1_VERDICT_2026-09-20.md`). Product path `src/t2_identity_delete_bridge.py` sends version 1 since A7; product-path live test pending. Needs hardware. The intended first product-path use is an orphaned Linux enrollment (Shape B), not normal use. |
| Enroll without a Catacomb backup | broker refuses |
| Unlock this Mac with the Linux-enrolled finger | macOS `loadCatacomb` then `syncTemplateListForUser:` deletes the SEP identity that is missing from `/Library/Catacomb`. `bioutil` count 1. Finger 1 still unlocks. |
| Match identity 2 on Linux after that macOS boot (Shape A) | SEP no longer holds it. Linux Catacomb still lists two. `t2-touchid-enroll list` disagrees. Finger 1 still matches. Machine-logged 2026-10-04 (`64214c4`, `271d65b`). |
| Linux-enrolled identity remains in SEP but no longer matches (Shape B) | Owner-reported 2026-12-01, not machine-log verified. The identity stays registered as a dead slot. Owner wording: the SEP refuses any non-signed keys. Not a correction of Shape A. `SEP_ORPHAN_DELETE_PURPOSE_2026-12-01.md`. |
| Copy Linux keybag onto macOS | Linux already uses the macOS `user.kb`. Identity 2 lives in the Catacomb. |
| Copy Linux Catacomb onto `/Library/Catacomb` | **untested, not proven closed.** The 2026-10-04 boot loaded macOS's *older* one-identity component with status 0 and then removed the extra SEP identity by list reconciliation, so SEP did not enforce a newer generation. The Linux component has never been presented to macOS. |
| Rebuild or edit a Catacomb blob to match | not possible. The blob is stateful, not a function of the identity set: the same identity re-sealed from 21440 to 28394 B and changed hash. Only SEP produces one. `CATACOMB_BLOB_STATEFUL_2026-10-24.md` |

This Air's `fprintd` is verify-only. `fprintd-list` shows a compatibility
name (`right-index-finger`). After the macOS boot, SEP holds Finger 1.
`-f any` matches that remaining enrolled finger.

## Protocol (short)

`src/t2_enrollment_protocol.py` is fail-closed. Envelope `0xe3ff8001`
generic statuses:

- Progress: 100–355, `enrollContinue` required.
- Presence: 63 present, 64 removed.
- Capture feedback: 74, 78, 85–88, 93, 98.
- Enroll fail: 66 cancelled, 67 failed, 68 timed out (`processEnrollFailReason:`).
- Finish: 51, 58, 62, 65, 80, 99, 502 (`operationEndsWithReason:`, no continue).
- State only: 60 (`changeState:` 3), 61 (`changeState:` 2). Operation stays
  running. 61 is not 64.
- Accessory 501 stays blocked.
- Remaining uint32 domain is explicit no-op or freeze.

The 24G830 image UUID used for that walk is
`099725C6-A182-39C2-8104-DA810DE9EDD7`. Recovery / BaseSystem caches do
not contain `BiometricKit`.

## Open

- Linux consistency, only if the operator asks:
  `t2-touchid-manage reconcile-external-deletion` (Path L in
  `IDENTITY2_NEXT_HANDOFF_2026-10-04.md`). Drops the stale local
  identity 2. Finger 1 stays.
- Cross-OS unlock: **reopened 2026-10-24, not closed.** The decoder
  fixture runs and passes on a macOS component
  (`CATACOMB_DECODER_FIXTURE_2026-10-24.md`), but the Linux component has
  never been through it or presented to macOS. The 10-04 load accepted an
  older file with status 0, so the deletion is the list reconciliation
  after the load, not a generation-hash rejection. A backed-up replace is
  the only test that settles it; a corrupt component is the error-269
  path that deletes Catacomb files. The replace can only ever be a
  **replay** of a blob SEP already sealed: the blob is stateful, so it
  cannot be rebuilt to match (`CATACOMB_BLOB_STATEFUL_2026-10-24.md`).
  Runbook: [`CATACOMB_REPLAY_MBA91.md`](CATACOMB_REPLAY_MBA91.md).
- One enroll with the generic-state patch, to see whether the host
  Catacomb persists without `recover-observed`, and to journal the
  ordinal after 355. That start mints a new identity. A following
  macOS boot has two recorded shapes: Shape A removed the SEP identity
  (items 9 and 10); Shape B, a 2026-12-01 owner report and not
  machine-log verified, may leave a dead SEP slot. Path M is still
  untested. See `SEP_ORPHAN_DELETE_PURPOSE_2026-12-01.md`.
- Native `fprintd` enrollment/deletion exposure.
- Multi-user mapped accounts.
- Product delete path sends version 1 since A7 (`2bba85d`); product-path live test pending. Needs hardware. The research probe already confirmed version 1 (`88c7070`). Purpose is cleaning orphaned SEP identities (a Linux-enrolled finger that remains in SEP but no longer matches), not normal use. The checklist is in `docs/TESTING.md`. Shape B is owner-reported 2026-12-01, not machine-log verified.
- Endpoint 7 mailbox first transaction: answered by the boot-state publication (`6f74efa`, `NEXT_STEPS.md` 2026-09-26). Capabilities `0x2`, a created and reloaded Linux bag, and later bag loads are what the sources show. Not every historical scoreboard attempt is thereby shown to succeed.
- `deep` sleep.

## Privacy

Do not commit keybags, Catacomb archives, mutation journals, inventory
logs, or DMA addresses. Inventory captures under
`docs/research/mba91/notes/INVENTORY_RO_*` are gitignored except
public summaries.
