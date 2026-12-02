# Opcode reference — canonical

One table per protocol layer. Dated notes under
`docs/research/mba91/notes/` are the evidence; this file is the
index. Where one dated note and this table disagree, the Conflicts section
cites both. Where the notes disagree with each other, this table
records the name it kept and the citation for the other.

Confidence is about **our** evidence, not about the vendor's naming:
**high** = repeated co-occurrence or a byte-exact decode, **medium** =
one clean observation, **low** = a guess worth testing.

## Read this first

There are three different number spaces. Equal hex across them is **not**
the same command.

| Layer | Carried by | Example |
| --- | --- | --- |
| BridgeXPC service envelope | `SERVICE_HEADER` (`<QIIQ`) | `0xE3FF8001` |
| Biometric command | `performCommand` / `<HHHH` header | `0x3d` |
| SEP/Catacomb state | command replies and on-disk `.cat` | state word `3`, `0x04` |

Two known traps, both recorded in
[`MESA_BENT_OPCODE_CROSSWALK.md`](research/mba91/notes/MESA_BENT_OPCODE_CROSSWALK.md):

- `0x08` (macOS `GetIdentityRecords`) and `0x42` (Linux identity list)
  do the same job with different commands. Not aliases.
- `0x27` is SKS lock state in our decode. Another tooling path uses
  `0x27` for something else; do not merge them.

## Layer 1 — BridgeXPC service envelopes

From `src/t2_enrollment_protocol.py`.

| Value | Name | Use |
| --- | --- | --- |
| `0xE3FF8000` | `BRIDGE_SERVICE_STATUS` | bridge-level status |
| `0xE3FF8001` | `SERVICE_STATUS` | enrollment status/events |
| `0xE3FF8003` | `SERVICE_ENROLLMENT_RESULT` | terminal enrollment result |
| `0xE3FF8004` | `SERVICE_STATISTICS` | counters |
| `0xE3FF800A` | `SERVICE_SKS_LOCK_STATE` | SKS lock state |
| `0xE3FF800E` | `SERVICE_ACCESSORY_AUTHORIZATION` | accessory auth |

## Layer 2 — Biometric command space

`in`/`out` are the `performCommand` payload and reply capacity, not
wire sizes. **Destructive** means it has emptied an identity count or
Catacomb state on this Air; do not run it as a probe.

| dec | hex | Name | ver | in | out | Conf | Destructive |
| ---: | ---: | --- | --- | --- | --- | --- | --- |
| 3 | `0x03` | enroll start | 1–2 | ACM/policy, 48 or 68 B | status | high | yes |
| 4 | `0x04` | unannotated histogram sample (not the layer-3 state word) | n/a | n/a | n/a | low | no |
| 8 | `0x08` | GetIdentityRecords | 1 | empty | 40 B/record | high | no |
| 12 | `0x0c` | cancel / stop | 1 | empty | 0 | high | no |
| 13 | `0x0d` | delete one identity | 1 (0 refused with `0xe00002c2` on this build) | one 20 B identity record, value 0, output capacity 0 | status, zero events | high on MBA91 research path | yes |
| 14 | `0x0e` | enrollContinue | — | empty | 0 | high | no |
| 15 | `0x0f` | maximum capacity | 1 | empty | 4 (`5` here) | high | no |
| 17 | `0x11` | getNodeTopology | — | ~20 B | 3060 B | high | no |
| 26 | `0x1a` | unannotated histogram sample | n/a | n/a | n/a | low | no |
| 33 | `0x21` | creation reference | 1 | option `0x100` | status | medium | yes |
| 38 | `0x26` | unannotated histogram sample | n/a | n/a | n/a | low | no |
| 39 | `0x27` | SKS lock state | 0–2 | uid u32 | 4 | high | no |
| 40 | `0x28` | biometrickitd info | 1 | empty | 23 | high | no |
| 44 | `0x2c` | accessory/bridge probe | — | — | — | low | no |
| 46 | `0x2e` | protected config | 1 | uid u32 | 32 | medium | no |
| 48 | `0x30` | getEnabledForUnlock | — | — | flag | high | no |
| 56 | `0x38` | Catacomb UUID | 0 | uid u32 | 16 | high | no |
| 58 | `0x3a` | Catacomb hash | 1 | uid u32 | 33 (status + 32) | high presence, low meaning | no |
| 60 | `0x3c` | Catacomb state list | 0 | empty | `<II>` records | high | no |
| 61 | `0x3d` | PrepareSaveCatacomb | 2 | 24 B context | 4 (blob size) | high | yes |
| 62 | `0x3e` | CompleteSaveCatacomb | 2 | 24 B context | `LTFC` blob | high | yes |
| 63 | `0x3f` | ConfirmSaveCatacomb | 2 | 24 B context | 0 | high | yes |
| 64 | `0x40` | LoadCatacomb | 1 | opaque `LTFC` blob | 0 | medium | yes |
| 65 | `0x41` | free capacity | 1 | uid u32 | 4 (`2` here) | high | no |
| 66 | `0x42` | per-user identity list | — | uid u32 | N × 20 B | high | no |
| 72 | `0x48` | delete user's identities | — | uid u32 | status | high | yes |
| 74 | `0x4a` | match path | — | — | — | medium | no |
| 76 | `0x4c` | bridgeServiceCheck | — | — | — | low | no |
| 80 | `0x50` | Catacomb group state | 0 | empty | 56 B × 64 | medium | no |
| 81 | `0x51` | global identity list | — | empty | N × 40 B | medium | no |
| 82 | `0x52` | GetBioDeviceList A | 1 | empty | ≤ 264 (6 × 44) | high | no |
| 84 | `0x54` | GetBioDeviceList B / I/O | — | ~20 B | ~83 B | high | no |

`0x0d` outcome is decided from the stable inventory, not the command status.

Decimal 4, 26, and 38 are the single unannotated samples in
[`MESA_OPCODE_ANNOTATIONS.md`](research/mba91/notes/MESA_OPCODE_ANNOTATIONS.md)
and the session histogram in
[`MESA_BRIDGE_OPCODE_NOTES.md`](research/mba91/notes/MESA_BRIDGE_OPCODE_NOTES.md).
Decimal 65 in that same unannotated group is `0x41`, already in this
table; the annotations follow-up says that call matches free capacity.

Evidence for the other biometric rows:

- Labels and counts: [`MESA_OPCODE_ANNOTATIONS.md`](research/mba91/notes/MESA_OPCODE_ANNOTATIONS.md)
- Bent crosswalk: [`MESA_BENT_OPCODE_CROSSWALK.md`](research/mba91/notes/MESA_BENT_OPCODE_CROSSWALK.md)
- `0x08` record layout and the SKS name for `0x27`: [`BRIDGE_GETIDENTITY_DECODE.md`](research/mba91/notes/BRIDGE_GETIDENTITY_DECODE.md)
- Histogram: [`MESA_BRIDGE_OPCODE_NOTES.md`](research/mba91/notes/MESA_BRIDGE_OPCODE_NOTES.md)

### Conflicts

- `0x27` (decimal 39): [`MESA_OPCODE_ANNOTATIONS.md`](research/mba91/notes/MESA_OPCODE_ANNOTATIONS.md) says match or bridge-status (medium) and says not to equate it with another path's SKS lock. [`MESA_BENT_OPCODE_CROSSWALK.md`](research/mba91/notes/MESA_BENT_OPCODE_CROSSWALK.md) and [`BRIDGE_GETIDENTITY_DECODE.md`](research/mba91/notes/BRIDGE_GETIDENTITY_DECODE.md) say GetSKSLockState. This table keeps the SKS name. The trap above still stands.
- `0x08`: the annotations table first said serviceStatus (medium). A later section of that note, the crosswalk, and the decode note promote GetIdentityRecords. This table uses GetIdentityRecords. The decode note records version 1, which this row now shows. The previous cell was blank.
- `0x2e` (46): annotations say near bridgeServiceCheck (low to medium). The crosswalk prefers bent `COMMAND_GET_PROTECTED_CONFIG`. This table uses protected config.
- `0x38` (56): annotations say a catacomb confirm or save family (medium). The crosswalk says Catacomb UUID. This table uses Catacomb UUID.
- `0x3c` (60): annotations say a saveCatacomb or catacomb-state family. The crosswalk says get-catacomb-state. This table uses Catacomb state list.
- `0x3a` (58): annotations say possible catacomb-adjacent (low). The crosswalk says partial and leave unmapped. This table says Catacomb hash (high presence, low meaning), which is a stronger name than either note.
- `0x3d` and `0x3e`: annotations group them as a load or save family (medium). The crosswalk names PrepareSaveCatacomb and CompleteSaveCatacomb. This table uses those names.
- `0x50` (80): annotations say near protocol or version bring-up (low). The crosswalk says catacomb group state. This table uses Catacomb group state.
- `0x0f` (15): annotations say near enroll (low, one sample). This table says maximum capacity (high). The four opcode notes do not contain that capacity measurement. The row was already here.

The 24-byte Catacomb context is `<II16s>`: uid, group, zero UUID.
`0x3d` returns the exact blob length that `0x3e` must return, and
`0x3f` commits. The full pipeline is in
[`CATACOMB_BRIDGE_SEQUENCE.md`](research/mba91/notes/CATACOMB_BRIDGE_SEQUENCE.md).

## Layer 3 — Catacomb and identity shapes

| Signal | Shape | Meaning |
| --- | --- | --- |
| `0x3c` record | `<II>` uid, state | `0xFFFFFFFF` = master; state `3` = present; `0x04` = needs save |
| `0x38` status `22` | `0x16` | no user component for that uid |
| `0x3a` reply | 33 B | byte 0 status, 32 B SEP state; **not** SHA-256 of a file |
| `0x42` record | `<I16s>` | uid + identity UUID, 20 B |
| `0x08` record | 40 B | uid + UUID + trailer |
| `0x41` / `0x0f` | u32 | free slots / capacity (this Air: 2 / 5) |
| on-disk user component | `bplist00` | `NSKeyedArchiver`, six top-level keys |
| secure blob | `LTFC` | 33-byte header (magic, version 10, uid, 21 reserved) + sealed payload |

The blob is **stateful**: the same identity re-seals to a different
length and hash. It cannot be computed or edited into agreement —
see [`CATACOMB_BLOB_STATEFUL_2026-10-24.md`](research/mba91/notes/CATACOMB_BLOB_STATEFUL_2026-10-24.md).

## Layer 4 — Enrollment statuses

From `src/t2_enrollment_protocol.py` and the 24G830 selector notes.

| Status | Meaning |
| --- | --- |
| 100–355 | progress; `enrollContinue` required |
| 60 / 61 | state changed, operation still running |
| 63 / 64 | finger present / removed |
| 51, 58, 62, 65, 80, 99, 502 | operation finished |
| 0–50, 52–57, 59, 69, 71–73, 75–77, 79, 81–84, 89–92, 94–97, 356–500, 503+ | exact no-op domain |
| `0xE3FF8001` ordinal 501 | user-501 status event |

## Sequences

```text
boot     0x52 -> 0x54 -> load user component -> 0x38/0x3a
         -> restoreAndSyncTemplates identities N
enroll   0x03 -> 0x0e (repeat) -> 0x3d -> 0x3e -> 0x3f
unlock   0x30 -> 0x27 -> 0x52/0x54 -> match (0x54, 0x4a, 0x0c)
         -> 0x3c -> 0x3d -> 0x3e -> 0x3f -> 0x38
```

## Evidence map

| Source | What it is |
| --- | --- |
| [`MESA_BENT_OPCODE_CROSSWALK.md`](research/mba91/notes/MESA_BENT_OPCODE_CROSSWALK.md) | our capture vs the bent codec, with match tags |
| [`MESA_OPCODE_ANNOTATIONS.md`](research/mba91/notes/MESA_OPCODE_ANNOTATIONS.md) | histogram and caller co-occurrence |
| [`MESA_BRIDGE_OPCODE_NOTES.md`](research/mba91/notes/MESA_BRIDGE_OPCODE_NOTES.md) | mining method and session histogram |
| [`BRIDGE_GETIDENTITY_DECODE.md`](research/mba91/notes/BRIDGE_GETIDENTITY_DECODE.md) | `0x08` record layout |
| [`CATACOMB_BRIDGE_SEQUENCE.md`](research/mba91/notes/CATACOMB_BRIDGE_SEQUENCE.md) | load/save timeline |
| [`ACCESSORY_PRIVATE_OPCODES_2026-09-07.md`](research/mba91/notes/ACCESSORY_PRIVATE_OPCODES_2026-09-07.md) | `0x52`/`0x54` accessory shapes |
| `src/bridge-xpc-probe.py` | read-only inventory opcodes |
| `src/t2_*_protocol.py` | framing, constants, fail-closed parsers |
| [`DELETE_D1_VERDICT_2026-09-20.md`](research/mba91/notes/DELETE_D1_VERDICT_2026-09-20.md) | `0x0d` version 0 refused with `0xe00002c2`, identity count unchanged |
| [`DELETE_D2_VERDICT_2026-09-20.md`](research/mba91/notes/DELETE_D2_VERDICT_2026-09-20.md) | `0x0d` version 1 deleted one identity; survivors exact |
