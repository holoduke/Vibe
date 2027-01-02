# How people stand (2027-01-01)

"Yeah the postures are really bad often. Look online for good references and create 50 different variants minimum."
"Make sure the hands including fingers are realistically placed." (the owner)

People who stood about played one of a few recorded idles, all with their feet 30 cm apart, their weight in the middle,
and hands that lay next to what they should lie on: every body of the cast has other shoulders, another belly, other
arms than the one the clip was made on. Now a posture is **a list of what touches what**, solved on the body that is
drawn: 74 postures (nine of them for a soldier in his vest), each also the other way round.

| What | Where |
|---|---|
| The postures: 13 ways to put the legs, 74 rows of legs + arms + head | `assets/character/stances.txt` (its head explains the columns) |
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

## A hand that goes to the body, and the hands of who speaks (2027-01-01)

Until now a gesture knew only where the wrist should be: the elbow was guessed, the shoulder stayed down, and the hand hung beside the neck it
was said to rub. Now `stance::reach` (`anim/stance.cpp`) works out the whole arm for a place (`Spot`: nape, scalp, chin, chest, watch, speak, offer,
point, wave), on the person's own body:

- **The shoulder blade goes first** (up 13 and ahead 10 degrees for the nape, up 21 for the scalp), then the upper arm, the forearm, the wrist.
- **The hand lies on the skin**: each identity's head and neck are measured from its own mesh (`Skull`: 17 rings of 24 directions, 2 cm apart;
  `StancesSys` keeps them). On six bodies the palm is 2 cm from the nape (its own thickness) and the finger tips 0.4 to 1.8 cm from the scalp.
- **On the way** the elbow bends before the upper arm rises, and the other way round going down: all at one pace, the hand swung out beside the
  head as in a wave. The target itself moves at a limited pace (7 rad/s), so that an elbow never changes sides from one picture to the next.
- While a hand is on the head the free look is damped to 30 %: the head does not turn out of the hand.
- **Who speaks** stands in his own posture with the arms hanging (a hand in a pocket or on a hip stays there; `stand_pick.h with_talk`). One hand or
  both come up with the words every six seconds or so (`Gesture::Talk`), go to a place, dip a little on the stressed word, stay there until the
  next, and go down again. The talking clips' arms are no longer used: in those the hands hung still in the air for 24 to 71 % of the time.
- `kimodo_live_listen_b` is not used any more (78 % of it is a hand beside the head that touches nothing).

To look at: `VIBE_NPC_GESTURE=-1` (everybody another gesture in turn), a ninth number of `VIBE_TEST_LINEUP` (`6`: they stand together and talk). To
find hands in the air in the clips: `VIBE_TEST_AIR=1 vibe_anim_tests "[.airhands]"`. Tests `[reach]`. Cost: 28 people who all gesture at once 0.26 ms a
frame more than 28 who stand.

## Soldiers on guard, from film (2027-01-02)

"Find more reference video for soldier postures." Looked at, about half an hour of film in the public domain (nothing of it is in the repository):
[traffic control points, Virginia](https://www.dvidshub.net/video/950081) and [Washington](https://www.dvidshub.net/video/950003),
[standing vigilant](https://www.dvidshub.net/video/950034), two days of a task force in Washington ([1](https://www.dvidshub.net/video/973901),
[2](https://www.dvidshub.net/video/973904)), [a security set-up](https://www.dvidshub.net/video/949942), and with rifles an entry control point
[of military police](https://www.dvidshub.net/video/999975) and [of an engineer battalion](https://www.dvidshub.net/video/931987). What they do:

- **Both hands on the vest**, what was seen most: on the shoulder straps, or at the side of the chest behind the edge of the front panel. The hand is a loose
  fist, its back to the front, half hidden. **The elbows hang**: beside the ribs at the height of the pouches, a hand's width from the body, never out like wings.
- One hand there and the other hanging; the two hands together before the belt, with the forearms resting on the pouches; in a jacket's pockets; one hand on the belt.
- In the stills looked at closely nobody stood with the hands behind the back, and nobody in a vest folded the arms.
- Feet about as far apart as the shoulders, turned out a little, the weight on both or on one leg. In twos and threes they half face one another and look past each other.
- With a rifle: on its sling before the body, muzzle down to the left, the right hand on the grip and the left one free or on the guard. A guard in the game holds his the same way.

These are estimates by eye from single pictures, not measurements. In `stances.txt` they are `strap_*`, `vest_*` and `kit_belly_*`: `Arm::Strap` and `Arm::Vest` in `stance.cpp`
put the palm on the measured outline of the vest itself, 6.5 and 13.5 cm under the shoulder joint, and the tests hold the upper arm within 48 degrees of hanging on every body. Hands behind the back come
a third as often for a soldier as for others (`stand_pick.h`). Not built: hands in the jacket's pockets, a hand on the belt.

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
