# Adaptive Cache Replacement Policy in SimpleScalar

## Overview

This project extends the **SimpleScalar** cache module with **LRU**, **FIFO**,
**LFU**, **MRU**, **Random**, and a heuristic adaptive selector. The adaptive
selector chooses a policy from recent access-pattern counters; it is not an
optimal-policy oracle and need not outperform every fixed policy.

**Correctness update (2026-12-30):** replacement ordering, invalid-way allocation,
fast-hit accounting, and periodic counter aging have been corrected. Existing
`tables/`, `plots/`, and `report/` describe the earlier implementation and have
**not** been regenerated. Do not use them as measurements of the corrected code.
See [the correction and test record](docs/CORRECTNESS.md).

---

## Core Concept

Different workloads favor different eviction policies. This project uses a
lightweight heuristic to select a policy at each access from the observed
sequence of cache-block addresses.

### Heuristic Logic

The system tracks:

* **Sequential Accesses (seq_accesses)**
* **Immediate same-block accesses (reuse_accesses)**, not arbitrary reuse distance
* **Other accesses (random_accesses)**, a catch-all class rather than proof of randomness

The policy is chosen using these ratios:

| Condition                              | Selected Policy |
| -------------------------------------- | --------------- |
| reuse_ratio > 0.6                      | LRU             |
| seq_ratio > 0.6                        | FIFO            |
| rand_ratio > 0.6                       | Random          |
| reuse_ratio > 0.35 && seq_ratio < 0.3  | LFU             |
| seq_ratio > 0.25 && reuse_ratio < 0.25 | MRU             |
| Default                                | Random          |

Rules are evaluated from top to bottom. An empty history returns LRU. Pattern
counters and per-block LFU counters are halved after every 4096 completed cache
accesses, regardless of whether the boundary access is a miss, hit, or fast hit.
FIFO tracks insertion age separately from recency. LFU counts the allocating
miss and every hit; equal-frequency victims are resolved by most-recent use.
All policies fill invalid ways before evicting valid data. Recency and frequency
metadata are maintained under all policies to support adaptive switching.

## Correctness tests

The tests compile and execute `config_cache/cache.c` itself with upstream
SimpleScalar headers and `misc.c`, using AddressSanitizer and UndefinedBehaviorSanitizer:

```sh
bash tests/run.sh /path/to/simplesim-3.0
```

GCC, Bash, and a configured SimpleScalar source checkout are required. This
checks policy victims, associativity, fast hits, counter aging, adaptive rules,
and 80,000 accesses against an independent array-based reference model. It does
not rerun the benchmark suite or validate complete target-program execution.

---

## Installation and Setup

Ensure SimpleScalar (v3.0) is installed:

```bash
git clone https://github.com/toddmaustin/simplesim-3.0.git
cd simplesim-3.0
```

Clone this project next to the simulator and back up the files before replacement:

```bash
git clone https://github.com/borut0/Adaptive_Cache_Replacement_Policy.git ../Adaptive_Cache_Replacement_Policy
test ! -e cache.c.before-adaptive
test ! -e cache.h.before-adaptive
cp cache.c cache.c.before-adaptive
cp cache.h cache.h.before-adaptive
```

Copy the modified cache implementation:

```bash
cp ../Adaptive_Cache_Replacement_Policy/config_cache/cache.c .
cp ../Adaptive_Cache_Replacement_Policy/config_cache/cache.h .
```

Now build the simulator:

```bash
make clean && make
```

Example usage:

```bash
./sim-cache -cache:dl1 dl1:128:32:4:a tests/bin.little/test-fmath
```

Where:

* `dl1` = Level 1 data cache
* `a` = Adaptive replacement policy
* `128` = Number of sets (512 lines and 16 KiB total with these parameters)
* `32` = Block size in bytes
* `4` = 4-way set associative

Example for other policies:

```bash
-cache:dl1 dl1:128:32:4:l   # LRU
-cache:dl1 dl1:128:32:4:f   # FIFO
-cache:dl1 dl1:128:32:4:r   # Random
-cache:dl1 dl1:128:32:4:u   # LFU
-cache:dl1 dl1:128:32:4:m   # MRU
```

To run user-defined programs:

```bash
./sim-cache -cache:dl1 dl1:128:32:4:a ../Adaptive_Cache_Replacement_Policy/program/binary/out4
```

---

## Folder Structure

| Folder             | Description                                                        |
| ------------------ | ------------------------------------------------------------------ |
| `config_cache`     | Contains modified cache configuration files (`cache.c`, `cache.h`) |
| `plots`            | Historical performance plots; not regenerated after correction      |
| `report`           | Includes detailed report and analysis                              |
| `tables`           | Historical benchmark statistics; not regenerated after correction  |
| `program`          | Includes user-defined program source and binaries                  |
| `workflow_diagram` | Contains system and policy workflow diagrams                       |
| `tests`            | Production-code regression harness and independent reference model |

## Licensing

The modified SimpleScalar files retain their original copyright and license
notices, including their nonprofit/noncommercial-use restrictions. This is not
a blanket MIT-licensed simulator; consult the notices in `config_cache/cache.h`
and `config_cache/cache.c` before reuse.

---

## Cache structure 
<img width="10084" height="932" alt="header_file" src="https://github.com/user-attachments/assets/c91a1f81-656b-4f4a-981e-e0fd690db3e4" />


## Workflow Diagram

The adaptive cache logic works as follows:
<img width="1627" height="4948" alt="main_logic" src="https://github.com/user-attachments/assets/110acc0a-3fea-49c9-a043-57665c219905" />



---

## Future Work

* Explore reinforcement learning (RL) or machine learning (ML)-based tuning

---

## Author

**Fenil Shah (25CS06020)**

---

## References

1. N. Megiddo, D. Modha, *ARC: A Self-Tuning, Low Overhead Replacement Cache*, FAST 2003.
2. D. Patterson & J. Hennessy, *Computer Architecture: A Quantitative Approach*.
3. SimpleScalar: [http://www.simplescalar.com](http://www.simplescalar.com)
