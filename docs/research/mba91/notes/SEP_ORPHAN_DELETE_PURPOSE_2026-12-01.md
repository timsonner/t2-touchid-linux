# Owner-reported SEP-orphan purpose of product delete (2026-12-01)

Status: owner-reported 2026-12-01, not machine-log verified

Machine: MacBookAir9,1. No identity UUIDs, keybag handles, addresses,
or biometric payloads. This note records an owner report. It is not a
machine log, and it does not replace the 2026-10-04 notes.

## What the owner reported

- Enrolling a finger from Linux works, and that finger matches in Linux.
- After booting macOS (or a firmware event), that Linux-enrolled finger
  is orphaned: the SEP refuses any non-signed keys, so it stops matching,
  but the identity stays registered in the SEP as a dead slot.
- The delete action's purpose is cleaning up those orphaned identities.
  It is not needed for normal use.

The product path (`t2-touchid-manage delete`) has not been run live.
The pending test must use Shape B. The checklist is in
[`docs/TESTING.md`](../../../TESTING.md), under "Product delete of an
orphaned Linux enrollment (pending)".

## Two macOS-boot shapes

These are two observed shapes. Neither corrects the other. Both may be
real, including after the 2026-11-30 bridgeOS change (`23P6068` to
`24P6005`). This note does not invent a mechanism past the owner's
sentence and the 2026-10-04 log lines already on record.

| | Shape A | Shape B |
| --- | --- | --- |
| When | 2026-10-04 | 2026-12-01 |
| Evidence | Machine-logged in the notes | Owner-reported, not machine-log verified |
| SEP | The extra identity is removed | The identity stays registered as a dead slot and stops matching |
| Host | Linux Catacomb still lists two; `t2-touchid-enroll list` exits 2 | Not separately logged |
| What to run | Not product delete. Path L (`reconcile-external-deletion`) drops the stale local record only if the operator asks | Product delete (`0x0d`), only on that spare slot, when the operator runs the pending checklist |
| Citations | `64214c4`, `271d65b`, [`MACOS_IDENTITY2_UNLOCK_2026-10-04.md`](MACOS_IDENTITY2_UNLOCK_2026-10-04.md), [`MACOS_IDENTITY2_LINUX_CONFIRM_2026-10-04.md`](MACOS_IDENTITY2_LINUX_CONFIRM_2026-10-04.md) | This note |

Shape A, in the 2026-10-04 notes: after the Linux-enrolled second finger
had `verify-match`ed on Linux, a macOS boot loaded the one-finger
`/Library/Catacomb` and `syncTemplateListForUser:` removed the extra SEP
identity because it was not in biometrickitd. `bioutil` showed one
template. On the next Linux boot the live SEP inventory no longer held
identity 2, the Linux host Catacomb still listed two, and
`t2-touchid-enroll list` exited 2. Product delete (`0x0d`) has nothing
in SEP to remove.

Shape B, this owner report: after a macOS boot or a firmware event, the
Linux-enrolled identity stays registered in the SEP as a dead slot and
stops matching. Owner wording: the SEP refuses any non-signed keys.
Product delete exists to clean that slot up. It is not needed for
normal use. There was no dated note and no hardware log in the tree for
this shape before this file.

## Linux enrollment already succeeded

Linux enrollment success in the tree is
[`LINUX_ENROLL_IDENTITY_2026-10-03.md`](LINUX_ENROLL_IDENTITY_2026-10-03.md).
That start froze after progress 355 (`ENROLL_OUTCOME_UNKNOWN`).
`recover-observed` persisted the SEP identity. `t2-touchid-enroll list`
showed count 2, both live and reconciled. After a Linux reboot,
`verify-post-reboot` returned count 2 and `fprintd-verify -f any`
matched the macOS finger and the Linux-enrolled finger
([`docs/FINDINGS.md`](../../../FINDINGS.md) items 6 and 7). This
2026-12-01 owner report is a later successful enroll, and it is not
machine-log verified. The generic-state patch enroll after `0b81657`
is a different start and is still unrun
([`docs/FINDINGS.md`](../../../FINDINGS.md) item 8).
