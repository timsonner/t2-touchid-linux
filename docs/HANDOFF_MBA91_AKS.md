# Handoff: MacBookAir9,1 AKS endpoint 7 (for upstream / bent agents)

Moved to [`RESEARCH_MBA91_AKS.md`](RESEARCH_MBA91_AKS.md), section
"Handoff for other agents (historical)", plus the "Resolution
(2026-09-26)" section in that file.

The September silence was a cold-boot precondition (the SMC boot record
had not been published), not a service-level silence. With the patched
`applesmc` publishing the boot state first, endpoint 7 answers
(`6f74efa`). The old handoff takeaway that called the silence
service-level, the scoreboard that called it a true mailbox silence,
and the 2026-09-13 note that called endpoint 7 selective are all cited
there. They conflict. Live Touch ID is [`FINDINGS.md`](FINDINGS.md).

This file stays so older links keep working.
