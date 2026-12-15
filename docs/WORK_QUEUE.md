# Hotel and engineering queue

IDs match the request. Check the owning paths in OWNERS.md before starting work in the shared checkout.

- [x] 0 Business hotel forecourt, taxi and passenger stopping lane, guards, porters and luggage.
- [x] 1 Free play after intro, then a one-time lobby lift exit scene with the General, driver, escorts and Ritler's account of the barracks.
- [x] 2 Split terrain shader compilation and check compiler headroom.
- [ ] 10 Retire failed raised ground paths, unused crash, rain and smoke switches and abandoned frame points.
- [ ] 9 Measure frame thread time for people placement, traffic and hard ground before and after worker dispatch.
- [ ] 3 Reproduce and fix flaky tests and take slow simulations out of routine runs.
- [x] 15 Monthly cleanup script for stale builds, worktrees and shader cache.
- [x] 14 Restore capacity for late arrivals including hikers.
- [x] 11 Replace floating point flag transport with integer fields.
- [x] 12 Reduce engine state and settings header fanout.
- [x] 17 Prevent Git LFS pointers from being deployed.
- [x] 18 Automate release build, tests, staging, smoke, three archives, notes and tag.
- [x] 19 Split the architecture map into linked system documents.
- [x] 20 Record fixed area ownership.
- [x] 21 Optimize shared and incremental builds.

## Verification and limits

- 0 and 1 - The stopping lane accepts vehicles. Two guards and two porters stand at the entrance. Taxi dispatch and luggage transactions are outside the current interaction set. The General wears a matching navy jacket and trousers. His arrival uses temporary synthetic narration. The scene was replayed directly and the descent trigger tested separately.
- 9 - See [frame measurements](systems/performance.md). Hard-ground waits and identity preparation meet the provisional budgets. Traffic dispatch still waits almost the full simulation time. Pose preparation still includes serial interactions.
- 10 - Removed raised-ground code and the old crash, rain and smoke comparison branches. The term “abandoned frame points” has no matching symbol in the tree. Retain active GPU timestamps until specific obsolete ones can be identified.
- 3 - Twenty more measured slow cases moved to the full run. Fixed a stale hooks check. The full run passed 1,482 cases and the quick run passed 1,440. No remaining intermittent failure reproduced.
- 15 - Cleanup is opt-in. The inventory run deleted nothing.
- 17 and 18 - Tested the LFS rejection path, release preflight and three-archive packaging on a fixture. A complete ship release needs a clean checkout and prior staging files. No tag was created.
- 20 - Roles map to paths. No individual developer names were assumed.
