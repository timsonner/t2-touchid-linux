# Research: MacBookAir9,1 AKS endpoint-7 bring-up

Branch: `research/mba91-aks-ep7`
Status: **historical scoreboard, superseded for the live state** by the
SMC boot-state publication (`6f74efa`, 2026-09-26). BridgeXPC Touch ID
is proven separately (updated 2026-10-04).

The September silence was a cold-boot precondition (the SMC boot record
had not been published), not a service-level silence. With the patched
`applesmc` publishing the boot state first, endpoint 7 answers. Current
narrative: [`FINDINGS.md`](FINDINGS.md). Operator log:
[`docs/research/mba91/notes/NEXT_STEPS.md`](research/mba91/notes/NEXT_STEPS.md).
This file keeps the 2026-09-03/04 scoreboard as history. Do not read it
as "Air has no Touch ID."

| Track | Status |
| --- | --- |
| Linux AKS EP7 mailbox | **Historical** (2026-09-03/04): silent under documented and bent-exact framing before the boot-state publication. Superseded for the live state by `6f74efa`. |
| BridgeXPC verify + Linux enroll | **DONE** (2026-10-04). See `FINDINGS.md` |
| macOS os_log / Mesa / BridgeXPC capture | **DONE** (2026-09-06): cold boot + enroll + unlock; see kit docs below |
| ESP `FDRData` | **N/A** on this Air after wipe: absent; Touch ID still worked |
| Raw SEP mailbox first transaction | **Answered** by the publication, not by os_log. See the resolution section below. |

## Resolution (2026-09-26)

`6f74efa` added `packaging/applesmc-t2-sep-boot/`. Cold Linux boots left
SMC `EFMV` at the `0xfe` sentinel and endpoint 7 silent. The publication
returned `response-received:1` for bridgeOS `23.16.16068.0.0,0`, epoch
1.0, and the following capabilities read returned `0x2` (that README,
and the 2026-09-26 standing block in `NEXT_STEPS.md`). The same boot
created and reloaded a Linux bag (operation `0x01` version 5, export,
reload, `set-system-keybag` onto `-501`, all status 0). Later,
`t2-keybag-load.service` loads the macOS-export bag through the
transport. `INVENTORY_RO_501_20260930-174149_PUBLIC_SUMMARY.md` and
`tools/AGENT_STATUS_2026-09-30.md` record `/dev/t2-aks` present with
`t2_sep_transport` plus the patched `applesmc`.

That answers the open item "raw SEP mailbox first transaction." It does
not show that every historical scoreboard attempt would now succeed.

## Handoff for other agents (historical)

Machine for this scoreboard: MacBookAir9,1, bridgeOS `23.16.16068` /
`23P6068`, SEP PCI `106b:1802`. Track A scope is
[`LAB_PROTOCOL.md`](LAB_PROTOCOL.md). Air Touch ID via BridgeXPC is a
separate result (`FINDINGS.md`).

What another agent can reuse from the September handoff
(`HANDOFF_MBA91_AKS.md`, kept as a pointer):

1. Do not burn the same AKS wire and ABI matrix on this Air without a new lever.
2. The handoff's own takeaway was: the silence is service-level, not a dead SEP mailbox, because ACM proves the transport. The scoreboard conclusion below says the opposite about the service traffic: no mailbox reply and no OOL DMA write. A later note disagrees with both "fully silent" readings: on 2026-09-13, with the minimal warm module, `load-keybag`, `set-system-keybag`, and password unlock returned status 0, while the `0x19` device-state canary and the capabilities query still timed out (`NEXT_STEPS.md`, the paragraph that calls endpoint 7 selective). The 2026-09-26 publication is the live resolution above. All three statements are kept. They conflict.
3. The lab header path was ruled out against the bent codec (bent exact wires still timed out).
4. macOS os_log / Mesa / BridgeXPC cold-boot, enroll, and unlock capture is done (2026-09-06). It is not raw mailbox OOL bytes.
5. Do not invent SBIO app or xART payloads. EP8 already NACKs SET_OOL.
6. Suggested reuse: cite the Air / `23.16.16068` negative matrix in compatibility notes, reuse the `aks_lab` / `t2-sep-lab` idea for other silent-endpoint bring-up, and cross-check the bent MacBook Pro startCPU and MSI path. The scoreboard already says that path was aligned and AppleKeyStore still diverged on this Air.
7. Capture kit: `tools/macos/capture-kit/`. ESP `FDRData` was absent after wipe and is not required here. Lane B ordering is `CATACOMB_BRIDGE_SEQUENCE.md`.

No keybags, Catacomb archives, or host sudoers helpers are in git.

## Hardware / software

| Item | Value |
| --- | --- |
| Machine | MacBookAir9,1 (this Air) |
| iBridge / bridgeOS | `23.16.16068` |
| Host (Linux park) | Omarchy / Arch. The September scoreboard ran on kernel `7.1.8-arch1-Watanare-T2-3-t2`. `tools/AGENT_STATUS_2026-09-30.md` records kernel `7.2.7-arch1-Watanare-T2-2-t2` after an upgrade dropped the modules and a rebuild restored them. This file does not state a later kernel. |
| PCI SEP | `106b:1802` BAR4 (`04:00.2`) — **not** audio `04:00.3` / `106b:1803` |
| Upstream proof | MacBookPro16,2 + bridgeOS `23P1072` only |
| Host (macOS capture) | macOS 15.7.9 (24G830), boot session `<BOOT_UUID>` |
| Keybags / catacomb | Prior Linux-era exports private; fresh post-enroll export optional; **not** on this branch |

## Final scoreboard

Historical record of the 2026-09-03/04 cold-boot matrix, before the
boot-state publication (`6f74efa`). The live state is the status line
at the top of this file. The conclusion below describes that matrix,
not a later boot.

### Cold-boot transport (research DKMS)

| Path | Result |
| --- | --- |
| Cold mailbox | `inbox/outbox=0x20001` after full power-off |
| SEP CPU at load | **Stopped** (`+0x8028=0x7f`); Apple start → `0x7a` / `+0x8048=0x1` |
| MSI (2 vectors) | Allocates; both fire on EP0 NOP / ACM |
| EP0 control NOP | **Reply ~1 ms** |
| EP0 AKS OOL register | **Success** (16 KiB in/out) |
| Passive `0xfd` discovery | **Empty** — 1 s and dual **10 s** phases `pre-ool` + `post-acm` (`records=0`) |
| ACM EP10 SCRD init | **Reply ~1 ms** |
| AKS EP7 `0x19` | **Timeout** `-110`, `ool_out_nonzero=0` |
| AKS EP7 `0x4d` | **Timeout** `-110`, `ool_out_nonzero=0` |
| `/dev/t2-aks` | Never created (capability hard-fails) |
| `/dev/t2-sep-lab` | Registered even when capability fails (`aks_lab`) |

### In-session (same conclusions, lab path)

| Probe | Result |
| --- | --- |
| Lab `aks` `0x4d`/`0x19`/`0x06` (v1/v2, time, bodies, mb-length matrix) | All **ETIMEDOUT**, TX/outbox only |
| Lab `aks` `0x2a` set_env (bent body) | **ETIMEDOUT** |
| Bent **exact** full-wire `0x4d`/`0x2a` via `ool-write`+`raw` | **ETIMEDOUT**, `ool_out=0` (rules out lab header/codec) |
| EP0 presence map Mandt EPs | **ACK:** 7, 10, **12**; **EREMOTEIO:** 1, 2, 3, 5, 8, 11 |
| EP0 opcodes `4`/`5` (size) on 7/10/12 | **EREMOTEIO**, SEP result `0x1` (answered reject; not silence) |
| EP0 opcodes `2`/`3` (addr) | **ACK** on 7/10/12 |
| EP0 `SECMODE_REQUEST` (op 20) | **OK** (data `1`) |

### Conclusion

Intel SEP **mailbox transport is healthy** on this Air (EP0 + MSI + startCPU +
EP10 ACM + EP12 SET_OOL). **AppleKeyStore service traffic on EP7 does not
answer** any documented opcode tried — including bent’s exact codec wires.
Silence is true (no mailbox reply and no OOL DMA write). This is not a simple
host wire-format bug relative to bent/MBP.

EP7 Touch ID stays parked. BridgeXPC Touch ID on this Air is proven
(2026-10-04): keybag load, unlock, match, PAM, and a Linux-enrolled
finger. See [`FINDINGS.md`](FINDINGS.md).

## Falsified hypotheses

| Hypothesis | Result |
| --- | --- |
| `usec_time=0` alone | Still silent |
| OOL must be DMA32 (<4G) | Still silent under 4G |
| RSD / biometric-port warm before load | Still silent |
| DMA-without-doorbell | `ool_out_nonzero=0` |
| ABI matrix `aks_cap_variant` 1–5 | All silent |
| Bent-compat frame (variant 6) | Silent |
| Missing MSI + startCPU + EP0 NOP | Bring-up works; AKS still silent |
| Only `0x4d` broken | `0x19` and `0x2a` also silent |
| Missed early `0xfd` ads (short listen) | Dual 10 s pre-ool + post-acm still empty |
| Lab AKS header ≠ bent codec | Bent exact wires still silent |
| Mandt standalone OOL size ops `4`/`5` | Rejected (`0x1`); addr ops `2`/`3` work |
| ACM OOL alias caused AKS mute | Restored ACM OOL; AKS still silent |
| Wrong PCI function (audio vs SEP) | SEP is `04:00.2`; audio is separate `04:00.3` |

## Research module parameters (this branch)

These knobs were added for MacBookAir9,1 endpoint 7 bring-up. They
defaulted on while that work was in progress. Since A6 they default off.
Do not ship the on values as upstream defaults.
`T2_TOUCHID_MBA91_WARM_SEP=1` writes the MBA91 profile column.
`probe_capabilities` is not part of that profile.

| Param | Default | MBA91 profile | Meaning |
| --- | --- | --- | --- |
| `aks_cap_zero_time` | off (since A6) | omitted | Stamp `usec_time=0` on capability |
| `aks_cap_trace` | off (since A6) | on | Log non-secret mailbox / DMA / status |
| `aks_cap_accept_any_ep7` | off (since A6) | omitted | Accept mismatched EP7 replies |
| `aks_cap_timeout_sec` | off (since A6); 0 uses the stock timeout | omitted | Capability mailbox wait |
| `aks_ool_dma32` | off (since A6) | on | Force 32-bit coherent OOL |
| `aks_cap_variant` | 0 (unchanged) | omitted | 0 stock; 1-5 framing A/B; 6 bent-compat |
| `aks_msi` | off (since A6) | on | 2x MSI before start/OOL |
| `aks_start_cpu` | off (since A6) | off | Apple `_startCPUGated` |
| `aks_ep0_nop` | off (since A6) | off | EP0 NOP (tag `0xfe`) after start |
| `aks_discover` | off (since A6) | off | Passive inbox listen for ads |
| `aks_discover_ms` | 10000 (unchanged; inert while discover is off) | omitted | Listen window; phases `pre-ool` and `post-acm` |
| `aks_acm_canary` | off (since A6) | on | EP10 OOL + SCRD init canary |
| `aks_device_state_canary` | off (since A6) | off | AKS `0x19` before capabilities |
| `aks_lab` | off (since A6) | on | Register `/dev/t2-sep-lab` even if capability fails |

## In-session lab

After research DKMS with `register_ool=1`, capability may still time out — that
**no longer** blocks userspace. `aks_lab` registers root-only `/dev/t2-sep-lab`
even if `/dev/t2-aks` stays disabled. OOL DMA remains pinned; `rmmod` blocked
until reboot.

```bash
# Install the lab binary somewhere writable (any username):
LAB="$T2_PRIVATE_DIR/t2-touchid/t2-sep-lab"
experiments/mba91/build-t2-sep-lab.sh "$LAB"
sudo "$LAB" status
sudo "$LAB" aks --op 0x4d --ver 2 --zero-time --timeout-ms 5000
sudo "$LAB" ep0 --endpoint 12 --opcode 2 --tag 20 --size 16384 --dma in
```

Ioctls: `STATUS`, `RAW_MB`, `OOL`, `EP0`, `AKS` (lab AKS path has **no**
operation whitelist). Do not log OOL payload contents from the driver.

Private MBA helpers (not in git): `force-rebuild-research-aks.sh`,
`ep0-ool-grid.sh`, `bent-exact-wire-canary.py`, `send-bent-wire.sh`,
`bent-codec/aks-transport.py` (from bentsignal).

## Install notes (Air)

- Full **power-off** between cold tests.
- `dkms remove` can restore stock into `extra/` — verify `modinfo -n` under
  `updates/dkms/` and research parms before reboot.
- Lab babysitting on MBA91: LUKS keyfile unlock, Grok Bot autostart, narrow
  sudoers for rebuild/lab/poweroff, stay-awake during long sessions.

## If resumed later

**Authorization:** this research proceeds under **Track A** — independent
ownership research (operator-owned hardware + biometric material, controlled
lab, operator's written authorization; no third party implicated). The
BridgeXPC A/B/C forks are unblocked. Scope, boundaries, and the future-agent
due-diligence checklist: [`docs/LAB_PROTOCOL.md`](LAB_PROTOCOL.md).

Priority (do not re-burn falsified Linux framing unless paired with a new lever):

1. ~~macOS os_log / Mesa / BridgeXPC enroll+unlock capture~~: **done** (2026-09-06).
   Opcode annotations in `docs/research/mba91/notes/MESA_OPCODE_ANNOTATIONS.md`.
2. **Answered (2026-09-26):** the raw SEP mailbox first transaction was the
   missing boot-state publication. `t2_sep_boot_state` returned
   `response-received:1` for bridgeOS `23.16.16068.0.0,0`, epoch 1.0, and
   the following capabilities read returned `0x2` (`6f74efa`,
   `NEXT_STEPS.md` standing block 2026-09-26,
   `packaging/applesmc-t2-sep-boot/README.md`). The same boot created and
   reloaded a Linux bag. Later boots load a bag through
   `t2-keybag-load.service`. Those sources do not show that every
   historical scoreboard attempt would now succeed. Do not re-burn the
   2026-09-03/04 ABI matrix as if this publication replayed it.
3. Use discovery/`0xfd` **only** if a recovered Intel host→disc packing appears;
   bent’s probe is passive-only; our dual-phase listen was empty.
4. Optional: keybag/catacomb re-export after this enroll; upstream issue with scoreboard.
5. **Do not** invent SBIO app opcodes, xART writes, or AKS body spray.
   EP8 SET_OOL already `EREMOTEIO`; EP12 is SSE-class (OOL ACK only — no app traffic).

## References

- Upstream: https://github.com/jmurth1234/t2-touchid-linux
- Bent bring-up / codec: https://github.com/bentsignal/t2-omarchy (`docs/touch-id.md`, `prototypes/t2sep-probe/aks-transport.py`)
- Fork branch: https://github.com/timsonner/t2-touchid-linux/tree/research/mba91-aks-ep7
- Local running log (private): `~/notes/mba-touchid-sep.md`

## macOS boot / enroll capture kit

Verified on MBA91 (2026-09-06): early LaunchDaemon + unified-log stream for
AppleKeyStore / SEP / BiometricKit, plus Device Management profile for
`PRIVATE_DATA`.

Kit path: [`tools/macos/capture-kit/`](../tools/macos/capture-kit/)
(procedure: [`README.md`](research/mba91/notes/README.md) and
[`CHECKLIST.md`](research/mba91/notes/CHECKLIST.md)).

Canonical flow: install daemon → `chmod 755` / `chmod a+r` on
`/var/log/t2-aks-capture` (so user/agent can verify without sudo) → confirm
growing `*.logstream.log` → install `EnablePrivateLogging.mobileconfig` via
System Settings → General → Device Management → confirm
`sudo log config --status` shows `PRIVATE_DATA` → cold reboot → re-chmod if
needed → enroll + lock-screen unlock → copy logs to `$T2_PRIVATE_DIR/` →
uninstall + remove profile.

ESP `FDRData`: **skip on this Air** (absent after wipe; not required for T2 Touch ID here).

Agent visibility on MBA91: with the Mac registered/connected, tools can read
logs as the login user after chmod; interactive sudo is not available to the
agent.

Does **not** capture raw SEP mailbox OOL bytes; that remains a later lever if
os_log sequence is insufficient.


## macOS capture — verified session (2026-09-06)

Status: **verified** on this Air (macOS 15.7.9). ESP FDR checked afterward — absent / N/A.

Kit: [`tools/macos/capture-kit/`](../tools/macos/capture-kit/) —
see [`VERIFIED_SESSION_2026-09-06.md`](research/mba91/notes/VERIFIED_SESSION_2026-09-06.md).

| Step | Result |
| --- | --- |
| Cold-boot LaunchDaemon + `log stream` | New boot UUID `<BOOT_UUID>`; stream grew (MB-class) |
| `PRIVATE_DATA` | Device Management profile (CLI `private_data:on` dead) |
| Non-root log read | Need `chmod 755` + `a+r` on `/var/log/t2-aks-capture` |
| Touch ID enroll (right index) | Captured: `biometrickitd` → Mesa / BridgeTransport / BridgeXPC |
| Lock-screen unlock | Captured: AKS lock-state; `getEnabledForUnlock→1`; catacomb `master.cat` save/confirm |
| Private log copy | `$T2_PRIVATE_DIR/t2-aks-capture/` (do this **before** EFI work) |

Raw logs / FDR / keybags are **not** on this branch.

Next: optional keybag/catacomb export; uninstall capture daemon + remove
profile. ESP FDR backup: **skipped** — path absent / not required (see below).


## ESP FDRData — absent / not required (2026-09-06)

Mounted `disk0s1` EFI after the verified capture session:

- `/Volumes/EFI` essentially **empty** (~844 KiB metadata only)
- **No** `EFI/APPLE/EMBEDDEDOS/FDRData` (and no `EMBEDDEDOS` on Preboot in a targeted search)
- Touch ID enroll + unlock had **already succeeded** without that tree

**Takeaway:** T1Bridge’s “preserve ESP FDR” gate does **not** apply as a hard requirement on this T2 Sequoia Air. Post-wipe macOS did not recreate the Apple EFI FDR path; biometric state observed in-capture is Mesa/BridgeXPC + catacomb (`master.cat`), not ESP FDR. Installing Omarchy/Linux will **not** regenerate Apple FDR — only dual-boot lab value.

Private capture logs remain under `$T2_PRIVATE_DIR/t2-aks-capture/` (not in git).

## Backup + teardown

Verified USB backup of capture logs, catacomb UUID tree, and keybags, plus
LaunchDaemon uninstall: see
[`docs/research/mba91/notes/BACKUP_AND_TEARDOWN.md`](research/mba91/notes/BACKUP_AND_TEARDOWN.md).

## Catacomb + Bridge sequence (lane B)

Mined load/save ordering from the verified macOS capture:
[`docs/research/mba91/notes/CATACOMB_BRIDGE_SEQUENCE.md`](research/mba91/notes/CATACOMB_BRIDGE_SEQUENCE.md).

Next A/B without dual-boot: cold reboot **with** enrollment present and compare
`loadCatacomb` / `restoreAndSyncTemplates` to the empty-store Phase A.

### Enrolled reboot A/B (done)

Boot `<BOOT_UUID>`: `restoreAndSyncTemplates identities 1`, hash len=32, identity `<IDENTITY_UUID>`. Catacomb dir UUID == Hardware UUID. Details in `CATACOMB_BRIDGE_SEQUENCE.md` Phase A′.

## EP7 wake from macOS?

See [`docs/research/mba91/notes/EP7_FROM_MACOS_NOTES.md`](research/mba91/notes/EP7_FROM_MACOS_NOTES.md).

Installed 24G830 AKS is SOURCE_VERSION `1827.120.2.703.1` (UUID `ef0c4f28-…`).
bent’s analysis already says capabilities is the first protected call; MBA91’s
failure mode is **mailbox silence**, not their framing bug. Fingerprint/Bridge
captures do not supply EP7 wake bytes.
