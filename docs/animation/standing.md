# How people stand (2027-01-01)

"Yeah the postures are really bad often. Look online for good references and create 50 different variants minimum."
"Make sure the hands including fingers are realistically placed." (the owner)

People who stood about played one of a few recorded idles, all with their feet 30 cm apart, their weight in the middle,
and hands that lay next to what they should lie on: every body of the cast has other shoulders, another belly, other
arms than the one the clip was made on. Now a posture is **a list of what touches what**, solved on the body that is
drawn: 65 postures, each also the other way round.

| What | Where |
|---|---|
| The postures: 13 ways to put the legs, 65 rows of legs + arms + head | `assets/character/stances.txt` (its head explains the columns) |
| One posture on one body: pelvis over the foot that carries, legs, spine, head, each hand on its place | `src/anim/stance.{h,cpp}` `solve()` |
| From one to the next: the weight leaves a foot, that foot steps, the weight comes; the arms on their own clocks | `src/anim/stance_layer.{h,cpp}` `Change` |
| The same in the animator: instead of a clip, before the breath, the look and the face | `stance_layer.cpp` `CharacterAnimator::stand` |
| Who takes which, and for how long | `src/npc/stand_pick.h`; the table in the game: `engine/vk_engine/systems/stances.h`, `people/stances.cpp` |
| A phone in the hand: reading, phoning, taking a picture | `src/anim/phone_grip.h`; the thing itself `engine/vk_engine/people/phone_prop.h` |
| Tests | `tests/anim/test_stance.cpp` `[stance]`, `tests/anim/test_phone_grip.cpp` `[phone]` |

To add a posture: a line in `stances.txt`, nothing else. Then look at it: `VIBE_TEST_POSTURE=<row>,0` with a line-up
([characters.md](../systems/characters.md#a-line-up-the-cast-side-by-side-2027-01-01)), and run `[stance]`.

## What is known about people who stand

- **Weight on one leg.** [J. W. Smith, "The act of standing"](https://actaorthop.org/actao/article/download/30890/35778/84435)
  watched 250 people who did not know it, in queues, stations and streets: 1810 attitudes, **79 % asymmetric**, 21 %
  symmetric; left and right about as often. Nearly all the weight is on one foot; the free one is ahead and to the side,
  its knee more bent; the shoulder on the carrying side is lower, the pelvis drops toward the free side.
- **Half a minute.** The same study: an attitude lasts 30 s on average, mostly 10 - 40 s, 93 % under a minute. In between,
  head, eyes and hands move while legs and trunk are still.
- **The feet.** [McIlroy and Maki, 262 adults](https://data.zhenzhi.com/details/1/903011102): 17 cm between the heels, 14
  degrees between the feet; large differences from person to person.
- **A hand at rest.** [Lee et al., "Relaxed hand postures"](https://www.jstage.jst.go.jp/article/jergo/44spl/0/44spl_0_436/_pdf),
  the arm hanging, bends at the three joints: index 28 / 25.5 / 13 degrees, middle 33 / 30 / 13, ring 25 / 34.5 / 12,
  little 17 / 32 / 16. The [wrist at rest](https://www.researchgate.net/publication/260839969) is about 16 degrees extended.
- **What they do.** [Observed at a bus terminal](https://lermagazine.com/?p=36054): most are on their phones, many passively
  on one leg.

## Measured in the game

101 people of the street cast, as drawn (`VIBE_DUMP_BODIES`):

| | before | now | people |
|---|---|---|---|
| between the heels | 29.6 cm | **17.0 cm** | 17 cm |
| feet turned out, left / right | 15.6 / 15.0 deg | **7.2 / 11.9 deg** | 7 deg |
| weight off the middle (0 both feet, 1 one foot) | 0.3 | **0.6** | 79 % on one leg |

`VIBE_OLD_STANCES=1` has everybody stand as the clips do, to compare. A posture is solved once, when somebody takes it; after
that only the legs and the hands are kept in place: 28 people before the camera cost 1.7 ms a frame, with the clips 2.1.

## Rules the solver keeps (the tests check them, on six bodies from slim to heavy)

- The mass is over the foot that carries; a foot on the ground does not move while somebody changes posture.
- A hand lies **on** the cloth, the other arm or the other hand: the clothes' outline of each body is measured (`Hull`).
  A wrist bends at most 62 degrees, and when the elbow has to go aside for the belly the hand gives way, not the wrist.
- An elbow goes round the trunk, never through it.
- Fingers at rest lie together and are curled as above; the skeleton's own rest fans them 33 degrees.
- A hand that lies somewhere makes no gestures; a hand that is free may scratch a head.

## At a phone

"Look man holding phone. Super ugly": a black block on top of a fist, at the belly. "The thumb should be in front. And the
other finger behind the device."

- Standing, people bend the **head 37 degrees**, the **elbow 99 degrees** and have the phone **34 cm** from the head
  ([20 people measured](https://revistas.um.es/sportk/article/download/577851/388981/2708661)); others found
  [33 - 45 degrees](https://pubmed.ncbi.nlm.nih.gov/25323467/) and [32 - 36 cm](https://pmc.ncbi.nlm.nih.gov/articles/PMC10706170).
- **One hand** is the commonest: 49 % of the people [watched in the street](https://uxmatters.com/mt/archives/2013/02/how-do-users-really-hold-mobile-devices.php),
  mostly with the right thumb; in [a poll](https://www.androidauthority.com/smartphone-pinky-hand-pain-poll-results-3622625)
  58 % rest it on the little finger.

So: three fingers behind it and round the far edge, the little one under it, the thumb on the glass, where it strokes down a
few times and rests. At the ear the phone goes with the **head** (it was tied to the chest, and hung at the collar of whoever
looked down) and its screen is dark. For a picture it lies on its side in two hands, thumbs on the glass, the left hand clear
of the lenses. Every grip was worked out on the game's hand against the slab by least squares (each finger touches, none goes
in), with the hand's axes **as `AnimationSet::Hand` has them**: with others the fingers were millimetres off.

`VIBE_TEST_PHONE=14|15`: everybody who stands is phoning, or taking a picture.
