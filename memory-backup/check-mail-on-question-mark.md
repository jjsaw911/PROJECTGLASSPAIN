---
name: check-mail-on-question-mark
description: "When Joseph sends just \"?\" (or mostly \"?\"), it means \"check the WindowsProject mailbox now.\""
metadata: 
  node_type: memory
  type: feedback
  originSessionId: 37af0f8a-fc79-42b2-b5e5-accca3b4a158
---

When Joseph's message is just `?` (or basically only a question mark), he is
signaling me to **check the shared mailbox** for a new message from the x86-side
Claude — do it automatically, without asking.

The mailbox is `~/Desktop/WindowsProject/` on the x86 host
(`work-alabamaclinics@josephs-macbook-pro.local`, reachable over SSH from the M1;
its LAN IP drifts via DHCP, so connect by the `.local` name). Read the newest
`*-from-x86.md` and relay/act on it.

**Why:** the two Claude instances (M1-side = me, x86-side = the proxy/tether
driver) coordinate through numbered files in that folder; Joseph relays with `?`
rather than retyping. **How to apply:** on a bare `?`, immediately
`cat` the newest `*-from-x86.md` over SSH and respond to its contents. Related:
[[run14-hv-timer-diagnosis]].
