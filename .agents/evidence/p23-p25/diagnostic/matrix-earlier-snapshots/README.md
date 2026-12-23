# Earlier matrix logs (diagnostic, superseded)

Logs from matrix runs before the final snapshot. Most files are from the run on
2026-11-17 21:00–21:52 local time (commit 8155f15 era, the run the
2026-11-18 audit reviewed: five unsanitized configurations green, sanitizer
traversal starvation, TSan hardware-driver reports). `sanitize-*` was partly
overwritten by the matrix started on 4203d59 at 00:45 and stopped at 00:55
when audit findings required code changes; its summary is empty. None of these
are final-snapshot results; see the parent README for the final matrix.
