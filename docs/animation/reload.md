# The reload: what the animator does, and what the game follows

(2026-12-13, agent "reload". Code: `src/anim/character_animator.h` WeaponDef and `CharacterAnimator`; the path is in
`character_animator.cpp` arms(), "THE RELOAD". Tests: `tests/anim/test_reload.cpp` `[reload]`. Sheets:
`vibe_animaimgrid reload <asset.qanim> <prefix>`.)

The game owns the reload's rules: the R key, the magazine count, no firing during a reload, the falling magazine, the
sounds and the HUD. The animator owns the motion and tells the game where the motion is.

## Inputs (CharacterAnimationInput)

| field | meaning |
|---|---|
| `reload_seq` | a counter; every change starts a reload (from the start, even during one) |
| `reloading` | true while the game's reload runs; false while the animator still reloads = **interrupted** (a shot, a weapon switch): the hand goes back to the gun at once, the phase is `None` |

Give the reload `weapon.reload_time` seconds (`game_loop.cpp` already sets `body_reload_left_` from it).

## Outputs (CharacterAnimator)

| accessor | meaning |
|---|---|
| `reloading_now()` | a reload runs |
| `reload_phase()` | `ReloadPhase::{None, MagOut, Fetch, MagIn, Chamber, Done}` |
| `reload_progress()` | 0 .. 1 of `reload_time` (0 when none runs) |
| `magazine_in_hand()` | the fresh magazine is in the support hand: from the pouch (`reload_grab`) until it is seated (`reload_mag_in`) only |
| `magazine_position()` | where to draw it, in the weapon frame (`view * weapon_offset * this`; props.cpp draws it) |

## The phases (WeaponDef, fractions of reload_time where each phase ENDS)

The game can schedule its sounds from these without polling: the event time in seconds is `fraction * reload_time`.
`reload_times(weapon)` returns them sorted and inside 0 .. 1; `reload_phase_at(weapon, u)` gives the phase at any `u`.

| phase | until | the support hand | game event at the END |
|---|---|---|---|
| MagOut | `reload_mag_out` | to the magazine in its well (`mag_well`), strips it down | **the old magazine is let go: drop it** (release sound) |
| Fetch | `reload_fetch` | to the pouch on the belt (`reload_belt`, from the left hip joint), takes a fresh one at `reload_grab` (pouch sound), back under the well | - |
| MagIn | `reload_mag_in` | pushes it up | **seated** (the click) |
| Chamber | `reload_chamber` | a long gun (`reload_slap`): slaps the bolt release on the receiver's left (`reload_bolt`); a handgun: back on the grip, the slide stop under the thumb | **bolt forward / slide forward** |
| Done | 1 | back on the fore-end / grip | the gun can fire (the game may allow it from `reload_chamber`) |

| weapon | reload_time | mag_out | grab | fetch | mag_in | chamber | slap |
|---|---:|---:|---:|---:|---:|---:|---|
| rifle (default, MR-7, LR-9) | 2.3 s | 0.18 | 0.42 | 0.58 | 0.68 | 0.84 | yes |
| service pistol (`pistol_hold.h`) | 2.2 s | 0.20 | 0.50 | 0.78 | 0.88 | 0.96 | no |

Where the hand goes on each long gun (`reload_points(w, mr7)`, called by `tps.cpp held_weapon_def` and
`engine/hold_probe.h weapon_as_game`; measured from the models as props.cpp places them): the MR-7's magazine ahead of the
grip (z -0.28 .. -0.21, down to y -0.41), the LR-9's power cell behind the grip (z -0.03 .. 0.01).

The gun's own model always shows its magazine (it is one mesh per material): between `reload_mag_out` and `reload_mag_in`
the gun still draws one. Hiding it needs the magazine as a part of its own in the model.

## Network

A remote player's reload is replicated already: `net::kFlagReload` in the player's state flags is set while
`body_reload_left_ > 0` (`multiplayer.cpp`), and the receiver turns its rising edge into `reload_seq` and the flag into
`reloading`. The remote body plays the same phases with its own `weapon`. No protocol change is needed. Known limits: a
reload started the moment the last one ended (no frame with the flag down) is not seen as a new one, and the flag
dropping a little early on the receiver (latency) cuts the Done phase short.

## Third and first person

The same path, in the weapon's frame: first person, the hand leaves the picture at the bottom on its way to the pouch and
comes back with the magazine. The gun is canted and its muzzle lifted while the reload runs (`tilt`, a long gun only).
