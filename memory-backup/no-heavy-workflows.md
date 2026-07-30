---
name: no-heavy-workflows
description: Joseph is usage-constrained — do NOT launch multi-agent Workflow/subagent runs; they burn the token budget catastrophically fast.
metadata: 
  node_type: memory
  type: feedback
  originSessionId: 37af0f8a-fc79-42b2-b5e5-accca3b4a158
---

**Do NOT use the Workflow tool / spawn multi-agent review or research fleets on this project.**
On 2026-07-18 Joseph burned ~5 HOURS of usage limit in ~30 MINUTES — caused by me launching
adversarial-review and research workflows (each spawns 15-30 subagents) on nearly every build.

**Why:** Even under an "ultracode / token cost is not a constraint" system flag, JOSEPH's actual
constraint (usage budget on an old-battery, tethered, long-haul project) OVERRIDES it. User intent wins.
And empirically on this project the workflows were **advisory** — every load-bearing answer came from
HARDWARE (the x86's live captures, Joseph's keypresses), not from agent inference. The one review whose
output mattered (caught a phantom-keystroke blocker in Keyboard.c) I could have done myself by reading
the ~500 lines carefully in one pass.

**How to apply:**
- Review code changes INLINE myself (single careful read + the artifact check, e.g. verify the built
  AutoGen PCD value / grep the FD) — no review workflows.
- Do NOT launch research workflows when the x86's live hardware work already answers the question
  (it usually does, and better).
- Build → verify the artifact → ship. Keep the loop cheap.
- If a task genuinely needs parallel agents, ASK Joseph first with a rough cost, don't just fire it.
- Prefer plain Bash/Read/Edit and direct reasoning. Cheap and sufficient for this work.

Related: the real work-product (firmware builds, the x86 mailbox coordination) is what matters; the
workflows added cost without changing outcomes. See [[apple-spi-hid-port]].
