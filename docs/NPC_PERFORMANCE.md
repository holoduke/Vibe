# NPC tick performance

## Repeating the measurement

Run the Catch2 binary containing `tests/test_npc.cpp` with the explicit
filter `'[.tickbench]'`. This benchmark is hidden from normal test runs.
Use a release build, run each revision separately, and alternate the order
to reduce the influence of CPU load and temperature. Compare checksums
under the same compiler and platform before interpreting time differences.

This fixture loads 16 authored navigation files and uses 481 agent slots.
The sites are separated by synthetic offsets on a test map with a ring road.
It visits Shoreside at 08:00, the mall at 13:00 and the station at 19:00,
in that order, in one continuous simulation. Each location runs 2,000
updates of 100 ms of game time. Timing covers World::update including the
system meters. Once per simulated second, the benchmark hashes the encoded
network state outside the timed interval. The checksum samples positions
and actions sent to clients. It cannot verify every internal state or the
visual interpolation between ticks.

## Local measurements

Apple silicon, Clang C++20 with -O2, five paired runs. Values below are
medians across runs of each location's median and 95th percentile, in
microseconds per simulation tick. Both versions use the same incremental
window update. The reference uses the pedestrian, snapshot and vehicle
code from b4102a31.

| Location | Median before | Median after | p95 before | p95 after | Checksum in both |
| --- | ---: | ---: | ---: | ---: | ---: |
| Shoreside | 139.8 | 123.8 | 171.8 | 149.3 | 3963736059 |
| Mall | 117.5 | 99.4 | 148.2 | 123.3 | 3533702045 |
| Service station | 72.2 | 55.6 | 92.6 | 70.5 | 3703707905 |

## What changed

1. Rotate the two view buffers after the simulation has read the current snapshot.
2. Collect scheduled pedestrians once for movement and separation, retaining slot order.
3. Keep hidden sleepers out of the steering grid until their zone wakes.
4. Publish pedestrian vehicle occupancy and walking predictions in one traversal.
5. Reuse the traffic query buffer for pedestrian separation.
6. Discard people and owned vehicles before repeated separation passes.
7. Stop separation when a pass makes no corrections. Keep the final overlap test.
8. Track each vehicle's slot within its grid cell for constant-time removal.
9. Track active sirens independently of traffic density. Preserve grid order for ties.
10. Stop occupancy and movement queries at the first blocker without allocating a list.
11. Compute the projected reach of each moving obstacle once per path sweep.
12. Defer oriented collision axes until bounding circles overlap.

The changes above were measured together. The timings do not establish an
individual speedup for every item. The fixture excludes rendering, network
transport and production terrain. Pedestrian work remains the largest
measured component at Shoreside.

## Window updates

The separate benchmark in `tools/perf/town.cpp` changes the occupancy of one
apartment every 20 ticks for 100,000 ticks. With a compact list of pending
arrivals and fades, a local run took 0.136 microseconds per update versus
1.665 with a full rescan during transitions. Both produced checksum
3004521724. The tests in `tests/test_npc_brain.cpp` compare the full packed
lights, travel timers, lit count and mean against a forced full scan.
