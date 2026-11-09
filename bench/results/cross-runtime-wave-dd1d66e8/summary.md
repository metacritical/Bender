### N = 1,000

| runtime | pass | spawn ms | wave ms | total ms | wall s | peak RSS MiB | notes |
|---|---:|---:|---:|---:|---:|---:|---|
| ruby-thread | 3/3 | 27 (26–45) | 22 (22–23) | 49 (48–68) | 0.08 | 89 |  |

### N = 4,000

| runtime | pass | spawn ms | wave ms | total ms | wall s | peak RSS MiB | notes |
|---|---:|---:|---:|---:|---:|---:|---|
| ruby-thread | 3/3 | 458 (444–471) | 53 (53–58) | 511 (498–529) | 0.56 | 301 |  |

### N = 10,000

| runtime | pass | spawn ms | wave ms | total ms | wall s | peak RSS MiB | notes |
|---|---:|---:|---:|---:|---:|---:|---|
| bender-procs-l0 | 3/3 | 11 (10–11) | 3 (3–3) | 14 (13–14) | 0.02 | 24 |  |
| bender-procs-l11 | 3/3 | 48 (48–48) | 4 (3–4) | 52 (51–52) | 0.05 | 33 |  |
| bender-fibers | 0/3 | — | — | — | — | — | SIGSEGV: `error: invalid upvalue environment` |
| go | 3/3 | 5 (4–6) | 3 (3–4) | 9 (8–10) | 0.01 | 32 |  |
| erlang | 3/3 | 6 (6–6) | 10 (10–10) | 16 (15–17) | 0.15 | 211 |  |
| python-asyncio | 3/3 | 26 (24–26) | 162 (161–179) | 188 (185–204) | 0.31 | 76 |  |
| python-gen | 3/3 | 1 (1–1) | 0 (0–0) | 1 (1–2) | 0.02 | 16 |  |
| ruby-fiber | 3/3 | 14 (13–14) | 28 (26–30) | 42 (40–43) | 0.07 | 31 |  |
| ruby-fiber-eager | 3/3 | 158 (121–167) | 43 (37–47) | 202 (158–213) | 0.27 | 503 |  |
| ruby-ractor | 3/3 | 2420 (2340–2503) | 42 (40–43) | 2461 (2382–2544) | 2.55 | 533 |  |
| ruby-thread | 0/3 | — | — | — | — | — | exit 1: `wave-thread.rb:47:in 'Thread#initialize': can't create Thread: Resourc` |

### N = 100,000

| runtime | pass | spawn ms | wave ms | total ms | wall s | peak RSS MiB | notes |
|---|---:|---:|---:|---:|---:|---:|---|
| bender-procs-l0 | 3/3 | 101 (97–113) | 28 (25–33) | 129 (122–146) | 0.17 | 185 |  |
| bender-procs-l11 | 3/3 | 535 (506–563) | 37 (33–46) | 572 (539–609) | 0.58 | 231 |  |
| bender-fibers | 0/3 | — | — | — | — | — | timeout (2.5 s CPU in 600 s wall, 139 MiB RSS at kill); 2 skipped after timeout |
| go | 3/3 | 57 (55–77) | 33 (33–40) | 91 (89–117) | 0.10 | 279 |  |
| erlang | 3/3 | 52 (52–66) | 88 (87–110) | 140 (139–175) | 0.29 | 440 |  |
| python-asyncio | 3/3 | 503 (498–556) | 1639 (1628–1645) | 2143 (2142–2185) | 2.28 | 499 |  |
| python-gen | 3/3 | 11 (11–12) | 3 (3–3) | 15 (15–15) | 0.03 | 36 |  |
| ruby-fiber | 3/3 | 122 (120–124) | 263 (260–280) | 384 (383–402) | 0.45 | 143 |  |
| ruby-fiber-eager | 3/3 | 2947 (2726–4358) | 1128 (1127–1286) | 4074 (3853–5644) | 4.33 | 3181 |  |
| ruby-ractor | 3/3 | 114946 (111239–126628) | 1964 (1901–2021) | 116911 (113139–128648) | 117.44 | 3256 |  |

### N = 500,000

| runtime | pass | spawn ms | wave ms | total ms | wall s | peak RSS MiB | notes |
|---|---:|---:|---:|---:|---:|---:|---|
| bender-procs-l0 | 3/3 | 599 (594–641) | 154 (148–161) | 748 (747–802) | 0.93 | 890 |  |
| bender-procs-l11 | 3/3 | 2759 (2739–2823) | 212 (209–269) | 2970 (2947–3093) | 2.99 | 1060 |  |
| bender-fibers | 0/3 | — | — | — | — | — | SIGSEGV: `error: invalid upvalue environment` |
| go | 3/3 (+1 rerun) | 426 (377–462) | 249 (221–268) | 648 (626–730) | 0.68 | 1368 | 1 noisy excluded (1 rerun) |
| erlang | 3/3 | 306 (304–410) | 470 (469–601) | 775 (774–1011) | 0.93 | 1457 |  |
| python-asyncio | 3/3 | 3798 (3646–3853) | 9405 (9106–9411) | 13209 (12752–13257) | 13.48 | 2369 |  |
| python-gen | 3/3 | 70 (67–77) | 17 (16–21) | 86 (84–98) | 0.11 | 127 |  |
| ruby-fiber | 3/3 | 1053 (1034–1080) | 1260 (1239–1553) | 2313 (2273–2633) | 2.43 | 662 |  |
| ruby-ractor | 0/3 | — | — | — | — | — | timeout (133.5 s CPU in 602 s wall, 3711 MiB RSS at kill); 2 skipped after timeout |

### N = 1,000,000

| runtime | pass | spawn ms | wave ms | total ms | wall s | peak RSS MiB | notes |
|---|---:|---:|---:|---:|---:|---:|---|
| bender-procs-l0 | 3/3 | 1371 (1335–1445) | 323 (316–787) | 1687 (1658–2232) | 2.05 | 1769 |  |
| bender-procs-l11 | 3/3 | 5063 (5016–5070) | 499 (492–692) | 5562 (5509–5762) | 5.58 | 2095 |  |
| bender-fibers | 0/3 | — | — | — | — | — | timeout (21.1 s CPU in 600 s wall, 1087 MiB RSS at kill); 2 skipped after timeout |
| go | 3/3 | 738 (664–1562) | 505 (469–669) | 1207 (1170–2231) | 1.26 | 2721 |  |
| erlang | 3/3 | 690 (630–750) | 970 (714–1115) | 1660 (1343–1865) | 1.83 | 2607 |  |
| python-asyncio | 3/3 | 7575 (7496–8489) | 19251 (19068–21989) | 26747 (26643–30478) | 27.11 | 3681 |  |
| python-gen | 3/3 | 188 (187–193) | 33 (33–33) | 221 (221–226) | 0.26 | 238 |  |
| ruby-fiber | 3/3 | 3345 (3330–3464) | 2489 (2459–3176) | 5834 (5789–6640) | 5.99 | 1358 |  |
| ruby-ractor | 0/3 | — | — | — | — | — | timeout (134.3 s CPU in 601 s wall, 3832 MiB RSS at kill); 2 skipped after timeout |
