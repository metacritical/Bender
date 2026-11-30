# AI-authored C3a-3 verification notes

This change is reporting and ownership-transition preparation only; it performs no wholesale reclamation.

Focused targets: `test-gc-nursery-pages`, `test-gc-nursery-state`, `test-gc-nursery-state-mutant`. The routing mutant family also includes `NO_MIXED_EXIT`. The state fixture forces an owner mismatch in a child and requires the heap verifier to abort.

C3b prerequisite: per-page cross-owner reachability signal plus sender/receiver page instrumentation. Existing xfb buckets describe owner/container edges rather than a complete per-page foreign reachability summary. Mixed-page exits alone do not prove that another owner cannot reach a pure page. The channel copy integration fixture does not currently expose sender and receiver page identities; no new channel-copy assertion is claimed here. Census SEALED eligibility remains a reporting-only necessary condition, not authority to reclaim.

On a mixed exit, the side table and owner chain detach immediately, including empty-list membership and side-table current. A fiber's listed cursor remains pinned until its next allocation or death. If an alternate already exists, either allocation route unpins and clears the detached cursor before routing, preserving the alternate's pin; otherwise the normal cursor transition handles it. The shared page is never reset. The focused fixture checks both allocation orders and the slab cursor verifier before and after fiber death.
