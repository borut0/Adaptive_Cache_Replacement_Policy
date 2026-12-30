# Cache-policy correctness update

The December 2026 correction changes cache behavior. Historical CSVs, plots,
and the project report remain unchanged as an archive; they are not results
for this revision. Rebenchmarking is required before making new miss-rate claims.

## Corrected behavior

- Invalid ways are allocated before any resident block is evicted.
- FIFO chooses the oldest insertion timestamp; hits do not change that age.
- LRU and MRU use maintained recency on all accesses. The recency chain stays
  current even while another policy is selected.
- LFU starts at one on allocation, counts ordinary and fast hits, saturates at
  `UINT_MAX`, and resets on replacement. Equal counts choose the most recently
  used candidate; this is a deterministic tie-break, not an additional heuristic.
- Pattern and LFU counters are halved after every 4096 accesses on all completion
  paths. Variable-sized blocks are traversed through way links, not array indexing.
- Fast hits require a valid previous block, including for the first address zero.
- Configuration printing recognizes all six implemented policies.
- Adaptive policy switches are tracked; the original selection thresholds and
  Random fallback are preserved. Immediate same-block access is not general reuse.

Insertion age, frequency, and recency are maintained even when the corresponding
policy is inactive. This avoids stale history when the selector changes policy.

## Checks

`tests/cache_policy_test.c` includes the production implementation directly and
uses a separate array-based oracle for fixed-policy victim and frequency checks.
It exercises 1-, 4-, and 8-way caches (including hash-table lookups), empty ways,
address zero, FIFO/LRU/MRU/LFU victims, repeated fast hits, all aging-boundary
paths, and all adaptive rule branches. Four 20,000-access traces are compared
against the oracle. Data writes, dirty writeback, invalidation/refill, and
frequency saturation are also checked. The harness frees its cache allocations and is run under
AddressSanitizer and UndefinedBehaviorSanitizer.
The local sandbox does not support LeakSanitizer's process inspection, so the
local invocation used `ASAN_OPTIONS=detect_leaks=0`; address and undefined-behavior
checks remained enabled. Run with normal sanitizer defaults outside that sandbox
to additionally enable supported leak checks.

Test dependency: upstream SimpleScalar revision
`e0e977fada7c7abd1586c71ac634ad784df194e2` from
<https://github.com/toddmaustin/simplesim-3.0>.
The module checks do not establish that archived target binaries can be rebuilt
or that the complete SimpleScalar executable builds on every modern host.

To repeat:

```sh
bash tests/run.sh /path/to/configured/simplesim-3.0
```

Some warnings originate in the legacy upstream source. A successful run must
end with `PASS: all cache policy regression checks` and no sanitizer diagnostics.
