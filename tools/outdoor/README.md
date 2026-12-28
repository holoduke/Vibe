# The open air's own life (2026-12-25)

The owner: "add much more stuff everywhere to make world alive. think of realistic stuff". Everything here moves by a closed form of the
session's clock (`anim_time_`), so every machine in a session has it in the same place and nothing is sent. Shared engine side:
`vk_engine/state/outdoor.h`, `vk_engine/places/outdoor.cpp` (models that are read near and given back far, copies that move, coming and going only while
nobody looks). `VIBE_LOG_OUTDOOR=1` logs what is read, what is drawn and what it costs the CPU.

## The yachts

Five sail slow rounds off the coast, two lie at anchor (before the beach, off the launch site's shore). Rules `engine/sailing.h`, drawing
`levels/city/code/yachts.cpp`, model `make_yacht.py` -> `levels/city/outdoor/yacht.mesh`, tests `[sailing]`.

- A round is a ring of marks whose legs keep off the wind (it blows offshore, east-south-east, and veers by 25 degrees): to get back up it she tacks.
  Speed by the course to the wind (1.5 to 3.4 m/s); the round fits a whole number of times in the clock's hour.
- Boom, jib, belly and heel follow the apparent wind of the weather now. She lifts on the game's own water (four samples near, one far).
- Night: two of the five stay out with red, green and white lights, each seen from its own side only; the anchored ones show one white light.
  In a storm nobody is out.
- Two people aboard: real ones within 70 m (hands on the wheel), modelled stand-ins from there on. Speedboats bump off the hulls.
- `VIBE_NO_YACHTS=1`; `VIBE_TEST_YACHT=<i>[,m[,deg]]` puts the player m metres from yacht i, deg round from her bow, looking at her.

## The hot-air balloons

Three, up in calm clear weather from 6:12 to 10 and from 16:18 to 20:12, never at night. Rules `engine/balloons.h`, drawing `levels/city/code/balloons.cpp`, model
`make_balloon.py` -> `balloon.mesh`, tests `[balloons]`. They drift down the wind over the low land, 75 to 200 m over the ground, a flight every half hour of the
clock. The burner blasts for three seconds every 24. They are not seen to take off or land. Three people aboard: real ones within 80 m (the pilot's hand at the burner), modelled ones from there on.

- `VIBE_NO_BALLOONS=1`; `VIBE_TEST_BALLOON=<i>[,m[,h]]` flies balloon i at any hour and puts the player m metres north of it, h over its basket.

## The paragliders and the kites

Three paragliders circle before the lookout on the upper hairpin (-2520, 3195) and over the trail (-2543, 1343): `engine/gliders.h`, `levels/city/code/gliders.cpp`,
`make_wing.py` -> `wing.mesh`. Three kites on Shoreside's beach on lines that end at a reel in the hands of people who stand there: `engine/kites.h`, `levels/city/code/kites.cpp`,
`make_kites.py` -> `kites.mesh`. Day and dry weather only. Tests `[gliders]`, `[kites]`.

- `VIBE_NO_GLIDERS=1`, `VIBE_TEST_GLIDER=<i>[,m]`; `VIBE_NO_KITES=1`, `VIBE_TEST_KITE=<i>[,m]` (m under 0: by the kite itself).

## Butterflies and bumblebees

One or none in every square of 8 m of flowering ground (the coast's meadow and the flower fields, by the very shapes the plants are set by), drawn within
17 m of the eye, growing from nothing over the last four. `engine/butterflies.h`, `places/insects.cpp`, `make_insects.py` -> `insects.mesh`, tests `[butterflies]`.

- `VIBE_NO_INSECTS=1`, `VIBE_TEST_INSECT=<k>[,m]` (0 orange, 1 white, 2 blue, 3 the bee).

## The dogs on a lead

The leashed dog of Shoreside's residents was a dozen cylinders in its owner's frame. It is a labrador with a body of its own now: the wild animals' skeleton and
renderer (`tools/wildlife/make_wildlife.py dog` -> `assets/character/wild_dog.bin`), rules `people/dogs.h`, tests `[dogs]`. It keeps beside its owner, noses about while he
stands, and its paws stand still while they bear. Every fourth hiker has one too. `VIBE_NO_DOGS=1`; `VIBE_TEST_DOG=<m>[,<ahead>]`: somebody walks a dog round before the player.

## Looking at them
`VIBE_TEST_OUTDOOR=<frame>:<KIND>=<spec>|..` goes through several in one run (KIND: YACHT, BALLOON, GLIDER, KITE, INSECT, DOG; the spec as that
kind's own hook takes it). `VIBE_LOG_OUTDOOR=1`: every 300 frames the CPU time (all, then kind by kind) and the parts drawn.

## Making the models

`blender -b -t 4 --python-exit-code 1 --python tools/outdoor/make_<yacht|balloon|wing|kites|insects>.py`. `outdoor_kit.py`: smooth surfaces, stand-in people, the writer. A group is
`<set>.<material>`; `d<metres>_` before a set: drawn within that only, `f<metres>_`: beyond it only.
