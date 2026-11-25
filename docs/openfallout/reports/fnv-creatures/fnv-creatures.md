# FNV creatures, milestone 1: they are there, they stand right, they walk

Branch `feature/fnv-creatures`, cut from `7f1cd93ea7`. Status: **approved by
the user on 2026-11-24 and committed (`64ab958cc6`). Not merged, not pushed.
The [follow-up](#follow-up-2026-11-24-magenta-records-and-the-green-box-on-victors-screen)
made after the approval is not committed: it waits for approval. The
pre-merge review has not been done yet.** Spec (amended while implementing):
workspace `docs/specs/2026-11-21-fnv-creatures-design.md`.

## What was missing

- The roadmap had creatures at 0%: the 1,578 `CREA` records loaded and
  rendered nothing. Every animal, robot and mutant was absent, among them
  Cheyenne in the Prospector Saloon, the bighorners in the Goodsprings pen
  and Victor in front of his shack.
- Nothing resolved what a creature reference *is*: 857 records take their
  model from a template, which is often a levelled list.
- The NIF reader threw away the one transform that places a rigid creature
  part (a dog's eyes, a robot's jet) against its bone.
- `ESM4::LevelledCreature` left three members uninitialised when a list had
  no flags subrecord.

## What it does now

- Creatures are in the cell: skeleton, every body part, right size, on the
  ground, with their idle; those that have a gait walk and wander like NPCs.
- 44 of 44 skeletons and all 198 part files the game ships were put on
  screen and looked at.
- A reference whose levelled template comes up with nothing, or with the
  game's "void" creature, is in the cell without a model, a body or a place
  in the mechanics.

## How it is implemented

Data, in `components/esm4` (pure functions, unit-tested)
- `creaturetemplate.*`: the template chain of a reference. Each aspect
  (model, traits, stats, base data, AI packages) comes from the first record
  of the chain that does not defer it. Levelled lists, lists within lists,
  loops and missing records are handled.
- `levelledpick.*`: which entries a level can come up with, and the pick
  among them by a seed, so a spawn point keeps its creature across reloads
  while neighbouring references differ.
- `creaturemodel.*`: part paths beside the skeleton; which kf files are a
  creature's own and which movement group each gives.
- `loadlvlc.*`: members initialised; a short entry layout is dropped rather
  than half read.

Game
- `mwclass/esm4creature.*`: `MWClass::ESM4Creature`, a mechanics actor like
  `ESM4Npc`. Per reference: the resolved chain, the model and parts, base
  scale and speed multiplier (both from the record that supplies the Stats
  aspect), mobility, and a wander package picked the way an NPC's is. The
  physics box comes from the skeleton's `BSBound`.
- Walk and run speed are what the creature's own gait files cover per
  second, measured once the creature is in the scene, times base scale and
  speed multiplier (`Class::getGaitScale`, applied in
  `mwmechanics/character.cpp` to the distance the animation carries the
  actor and to its pace). A creature whose gait covers no ground does not
  walk.
- `mwrender/esm4creatureanimation.*`: the skeleton dressed in its parts. A
  skinned part binds to the bones by name (`esm4skinnedpart.*`, factored out
  of `ESM4NpcAnimation`, which now shares it). A rigid part hangs from the
  bone its file names. What a part animates by itself (a screen, a tread)
  runs on the clock, not on the body's animation time.
- Animation files are found by the **sequence name inside the file**, not by
  file name: the deathclaw's walk is `locomotion/mtfoward.kf`, the alien's
  `forwardwalk.kf`. Each candidate (beside the skeleton or directly in
  `locomotion/`, not of a weapon, sneak or swim set) is opened once per
  skeleton and cached (`ESM4CreatureAnimationFiles`, owned by
  `MWRender::Objects`).
- `mwrender/animation.cpp`: Morrowind's "additional animation sources" are
  looked for only on Morrowind's own actors.
- `mwworld/manualref.cpp`: creatures can be created at run time (the gallery
  below uses it; `PlaceAtMe` will).

Rigid parts and the discarded root transform
- 56 of the 198 part files are rigid. Their root carries a "Prn" string
  naming the parent bone; ten of them (four dog eye sets, the Mister Gutsy
  jet, five protectron parts) also carry a rotation on the root that places
  them against it.
- `Nif::NiNode::read` resets the root's transform, which is right for a
  model placed in a cell. It now keeps the value
  (`mDiscardedRootTransform`); the loader records bone and transform as user
  values on the template; only the creature renderer applies them, on a
  node of the instance. NPC head parts and placed models are untouched.
- Before, Cheyenne's eyes sat at her ears; after, in the sockets:

  ![Dog eyes before and after](dog-eyes-before-after.jpg)

## How it was tested

### Unit tests

65 new tests, all passing:
- `Esm4CreatureTemplateTest` (17): chains, loops, a creature that is its own
  template, missing records, lists within lists, a list that contains
  itself, a list that comes up empty, which record supplies an aspect.
- `Esm4LevelledPickTest` (14): empty list, every entry above the level,
  certain and negative chance of nothing, seed stability, neighbouring
  seeds reaching every entry.
- `Esm4CreatureModelTest` (20): file-name sets including degenerate names,
  sequence-to-group mapping, candidates, preference and order independence.
- `Esm4LoadLvlcTest` (7): flags subrecord present and absent, a list without
  entries, an entry of the wrong size, the short entry layout.
- `NifNodeTest` (2) and `NifOsgLoaderTest` (5): the parent bone string, the
  recorded root transform, and the cases that must record nothing.

Full suites on the final build: `components-tests` 1,708 run, 1,693 pass, 8
skipped (need game data), 7 fail; the 7 are the Euler-angle tests that fail
on this machine before any of this work. `openmw-tests` 582 of 582 pass.

### The gallery: every skeleton and every part file

`./play.sh --crea-gallery` creates one creature record after another on the
measured clear floor of `NellisHangar1`, with the per-frame tracer attached.

**Walk tour, one record per skeleton** (film `filmstrip-gallery-walk`: 565 s,
100 ms asked, 5,560 frames, 9.8 a second; three recorder gaps of 1.6 to
2.4 s at 64, 274 and 511 s). Each creature stands 1.5 s, is sent along a
line of 250 to 700 units, and back. All 44 stations ran: 42 put a creature
on screen, 2 are correctly nothing.

![Walk tour, stations 1 to 24](gallery-walk-1.jpg)
![Walk tour, stations 25 to 44](gallery-walk-2.jpg)

- 32 walk. Tracer numbers for the way out, one row per frame:

| # | record | scale | box half-extents | walked | speed / gait (units/s) | heading − bearing | strayed | moved off after |
|---|---|---|---|---|---|---|---|---|
| 2 | CrBloatFly | 1.00 | 33 × 33 × 27 | 669 in 4.0 s | 168 / 175 | +0.0° | 0 | 0.02 s |
| 3 | CrBrahmin | 1.25 | 96 × 96 × 57 | 447 in 8.3 s | 54 / 55 | +0.0° | 0 | 0.10 s |
| 4 | CrCentaur | 1.00 | 103 × 103 × 49 | 485 in 8.3 s | 58 / 59 | +0.0° | 0 | 0.06 s |
| 5 | MoeTheCentaur | 1.10 | 118 × 118 × 56 | 561 in 8.8 s | 64 / 65 | +0.0° | 0 | 0.12 s |
| 6 | VSpawnSpecialTier4DeathclawSmallGypsum | 0.50 | 63 × 63 × 44 | 283 in 4.8 s | 59 / 60 | -0.6° | 8 | 0.02 s |
| 7 | VNiptonLegionMongrelAttack | 1.00 | 54 × 54 × 36 | 242 in 4.4 s | 55 / 57 | -0.0° | 0 | 0.13 s |
| 8 | NVCompanionEdEUpgradeWeapons | 1.00 | 63 × 63 × 48 | 645 in 4.0 s | 162 / 169 | -0.0° | 0 | 0.04 s |
| 10 | v34Guard | 1.00 | 29 × 30 × 60 | 352 in 3.9 s | 91 / 96 | -0.7° | 14 | 0.14 s |
| 11 | NellisAntWorkerExplosive | 0.15 | 73 × 73 × 23 | 336 in 8.4 s | 40 / 41 | +0.0° | 1 | 0.01 s |
| 13 | CrMirelurk2 | 1.00 | 92 × 92 × 74 | 431 in 5.6 s | 76 / 77 | +0.0° | 0 | 0.07 s |
| 14 | CrLakelurkCG | 1.00 | 57 × 57 × 74 | 300 in 10.2 s (time limit) | 30 / 30 | -1.2° | 9 | 0.15 s |
| 15 | CrMisterHandyNV | 1.00 | 68 × 66 × 70 | 319 in 4.2 s | 76 / 79 | +0.0° | 0 | 0.03 s |
| 16 | CrMoleRat | 1.00 | 68 × 68 × 32 | 308 in 7.4 s | 42 / 43 | +0.0° | 0 | 0.05 s |
| 17 | VCrTier2NightStalkerSmall | 0.75 | 53 × 53 × 24 | 242 in 3.7 s | 65 / 68 | +0.0° | 0 | 0.03 s |
| 18 | GSBigHorner | 1.50 | 114 × 114 × 91 | 541 in 5.0 s | 109 / 112 | +0.0° | 0 | 0.12 s |
| 19 | VCrTier4CazadorMedNR | 1.00 | 101 × 99 × 37 | 676 in 1.4 s | 476 / 542 | +0.0° | 0 | 0.09 s |
| 21 | NVCrGoldenGecko | 1.25 | 86 × 86 × 56 | 398 in 7.0 s | 57 / 59 | +0.0° | 0 | 0.09 s |
| 22 | NVRatCaveROUS | 2.00 | 102 × 102 × 45 | 483 in 4.5 s | 108 / 112 | +0.0° | 0 | 0.08 s |
| 23 | NVCrGiantMantis | 1.00 | 65 × 72 × 47 | 329 in 7.5 s | 44 / 45 | +0.0° | 0 | 0.03 s |
| 27 | Lucky38SecuritronMkI | 1.00 | 82 × 82 × 92 | 452 in 3.9 s | 115 / 120 | +0.0° | 0 | 0.11 s |
| 28 | CrSporeCarrierFD | 0.80 | 41 × 40 × 33 | 276 in 3.8 s | 73 / 77 | -0.0° | 0 | 0.02 s |
| 30 | NVCRTumbleweed | 1.00 | 83 × 83 × 59 | 1975 in 16.0 s (time limit) | 124 / 237 | +93.5° | 890 | 0.03 s |
| 32 | SVProtectron | 1.00 | 49 × 49 × 65 | 250 in 10.2 s (time limit) | 25 / 25 | +0.0° | 0 | 0.04 s |
| 33 | CrAnt3Queen | 1.00 | 283 × 271 × 80 | 670 in 6.2 s | 109 / 112 | -0.3° | 37 | 0.08 s |
| 34 | CrRadroach | 1.00 | 52 × 52 × 12 | 331 in 3.8 s | 86 / 90 | -0.0° | 0 | 0.10 s |
| 35 | CrBarkScorpion | 0.35 | 58 × 58 × 21 | 259 in 4.1 s | 63 / 66 | +0.0° | 0 | 0.01 s |
| 36 | CrRobobrain | 0.33 | 74 × 74 × 72 | 309 in 9.3 s (time limit) | 33 / 34 | +0.0° | 0 | 0.13 s |
| 37 | CrSentryBotMGHard | 1.00 | 66 × 63 × 68 | 354 in 3.9 s | 92 / 96 | +0.0° | 0 | 0.06 s |
| 39 | FFMutantCamp01Behemoth | 1.00 | 86 × 80 × 107 | 505 in 4.9 s | 102 / 108 | -0.9° | 19 | 0.06 s |
| 40 | JacobstownNightkin | 1.00 | 54 × 54 × 76 | 350 in 4.2 s | 83 / 87 | -2.2° | 13 | 0.04 s |
| 41 | DLC03CrSuperMutant4GatlingLaserA | 1.00 | 63 × 66 × 75 | 351 in 3.8 s | 92 / 96 | -2.9° | 32 | 0.03 s |
| 43 | DLC01CrTrog2 | 1.00 | 48 × 48 × 38 | 354 in 3.8 s | 92 / 96 | +0.0° | 0 | 0.08 s |

- 31 of the 32 kept to the line: mean heading within 2.9 degrees of the
  bearing, speed between 88% and 100% of the gait's (the leg includes the
  start), moved off within 0.15 s of the order.
- Not examined further: the cazador covered its leg in 1.4 s at 88% of its
  gait speed, the lowest of all; every other walker is at 94% or more.
- The tumbleweed (30) does not: its gait file moves the root along -X, the
  controller assumes +Y, so it travels at right angles to its heading and
  never arrives. No reference of it is placed in the game.
- The ant queen (33) rose 29 units for 0.4 s, twice, at the far end of her
  line, on the ground throughout. Her box is 566 units wide; a wood wall
  chunk lies 362 units from that spot with its top 27 units above the floor.
  The whole box rides up on whatever is under one corner of it.
- 10 stand: two turrets, Festus, both Mr House records and the spore plant
  (immobile by their records), and LegionCreature, the alien, the raven and
  the FEV subject (see known deltas). 2 are nothing, correctly: the void
  creature and a levelled turret whose list came up empty.
- The body faces the way it goes, out and back, for every walker. Eight
  cut-outs along each walk, all seven sheets looked at:

  ![Legs 1](walk-legs-1.jpg)
  ![Legs 2](walk-legs-2.jpg)
  ![Legs 3](walk-legs-3.jpg)
  ![Legs 4](walk-legs-4.jpg)
  ![Legs 5](walk-legs-5.jpg)
  ![Legs 6](walk-legs-6.jpg)
  ![Legs 7](walk-legs-7.jpg)

- Every 100 ms frame round the start and round the arrival, turn and restart
  was stepped through for a quadruped (mongrel), a biped (ghoul), a hoverer
  (Mister Handy) and a robot (securitron). Starts are clean: no pop, no
  floating, feet on the floor. The turn-round is a half turn in about 0.5 s:
  the dog pivots on the spot, the ghoul walks an arc.

  ![Mongrel start](steps-mongrel-start.jpg)
  ![Mongrel turn](steps-mongrel-end.jpg)
  ![Ghoul start](steps-ghoul-start.jpg)
  ![Ghoul turn](steps-ghoul-end.jpg)
  ![Mister Handy start](steps-misterhandy-start.jpg)
  ![Mister Handy turn](steps-misterhandy-end.jpg)
  ![Securitron start](steps-securitron-start.jpg)
  ![Securitron turn](steps-securitron-end.jpg)

**Part tour, every part file** (film `filmstrip-gallery-parts`: 375 s, 250 ms
asked, 1,496 frames, no gaps). 86 records chosen so that together with the
walk tour every one of the 198 part files is worn by someone; each posed
3.5 s, camera at 1.5 times its size. All 86 appeared, all five sheets looked
at.

![Parts 1](gallery-parts-1.jpg)
![Parts 2](gallery-parts-2.jpg)
![Parts 3](gallery-parts-3.jpg)
![Parts 4](gallery-parts-4.jpg)
![Parts 5](gallery-parts-5.jpg)

- Parts are complete and in place: dog eye sets (Cheyenne, the NCR guard
  dog, Rex with his brain case), protectron domes, lasers and Primm Slim's
  hat, Mister Gutsy's jet and tools, securitron screens, sentry bot
  weapons, super mutant armour sets, ED-E's upgrades.

  ![Close-ups](parts-closeups.jpg)

- 18 of the 130 records shown in the two tours render magenta, wholly or in
  part, because a texture they name is in none of the game's archives (base
  game and all add-ons searched by file name). 17 are Fallout 3 leftovers:
  the mirelurks, the behemoths, the Pitt trogs, a Broken Steel super mutant,
  the Outcast robobrain, protectron and sentry bots, Fawkes' clothes, the
  Enclave deathclaw's head gear. The 18th is one of the two alpha male
  deathclaw meshes. None of the 18 is a record the game itself puts in the
  world: the gallery shows them because it creates every record (census in
  the follow-up below).

### The saloon, with Cheyenne

`./play.sh --saloon-dog`, camera and tracer on Cheyenne (film
`filmstrip-dog-b`: 90 s, 100 ms asked, 839 frames; four recorder gaps of 1.5
to 2.0 s at 0.4, 64.8, 71.6 and 79.1 s).

- Tracer, 12,488 rows: on the ground in every row, height 3457.00 to
  3457.12. 7,427 walking rows: heading minus travel direction median 0.0
  degrees, 90th percentile 1.3, speed median 56 units/s against a gait of
  57.
- 12 starts and 13 stops in the film. Stepped through frame by frame: five
  starts (9.1, 20.4, 32.3, 64.5, 83.5 s) and six stops (15.5, 26.0, 31.9,
  50.9, 68.5, 83.1 s).

  ![Start at 9.1 s](saloon-cheyenne-start.jpg)
  ![Stop at 15.5 s](saloon-cheyenne-stop.jpg)
  ![Three more starts, three more stops](saloon-cheyenne-more.jpg)
  ![The short episodes](saloon-cheyenne-turns.jpg)

- She comes to rest and moves off without a visible pop or slide.
- Every change of direction is a pivot on the spot done within one to three
  frames (0.1 to 0.3 s), without stepping. See known deltas.
- She moves off while still turning: in the first 0.1 to 0.3 s of each walk
  her travel lags her heading by 15 to 30 degrees (15 episodes in the
  trace, all at a start).
- One jump: at 20.4 s, on the first frame of a walk, she moved 11.3 units in
  one frame, sideways to her heading. She had just pivoted on the spot; a
  wall section's origin lies 63 units north of it, her box reaches 63 units
  along its length, and the jump was to the south. It happened once in the
  trace's 15 starts. At 100 ms it is not visible in the film.
- The cast is unchanged by the shared skinned-part code: Joe Cobb, the
  settler, Sunny Smiles and Trudy shot from the front with this build,
  compared by eye with the approved NPC-fidelity shots, not diffed.

  ![Cast](saloon-cast.jpg)

### Goodsprings

- The pen (`./play.sh --goodsprings-creatures`): three bighorners, textured,
  on the ground, at the record's 1.5 scale; still standing in the pen in a
  second shot 100 s later, after being switched off and on twice.

  ![Bighorner pen](goodsprings-pen.jpg)

- Victor (`./play.sh --goodsprings-victor`, film `filmstrip-victor-a`: 30 s,
  100 ms, 300 frames, no gaps): stands in front of his shack with his face
  on the screen and sways; none of his three packages is wander-like, so he
  does not leave. A fixed green bar lies across the screen: a helper shape
  the game does not draw, removed in the follow-up below. The dark blue
  shapes at the edges of the frame are the player's own body, which stood
  at the camera (the scenario now puts the player behind it). No tracer was
  attached to him: his height above the ground was not measured.

  ![Victor](goodsprings-victor.jpg)
  ![Victor over 30 s](victor-30s.jpg)

- The game places no geckos round the town (the spec expected some): six
  bighorners, three ravens, Victor, and two disabled mantis nymphs.

### What the instruments could not see

- Films sample at 100 ms (250 ms for the part tour); the recorder dropped
  the gaps listed above. Anything shorter than a frame interval is only in
  the tracer, which records every simulation frame but no picture.
- In the saloon film the follow camera was behind a wall poster from 41.2 s
  to at least 46.2 s: the start at 45.4 s and the short episode at 41.7 s
  were traced but not seen.
- The first Victor film was 38 s of sky: a first-person camera turns with
  any pointer movement over the window. Both Goodsprings scenarios now hold
  the camera by script; the film above is the second.
- Not looked at: the ravens in Goodsprings, the three bighorners outside the
  pen, creatures in any other cell, Doc Mitchell and Easy Pete after the
  skinned-part refactor.
- The original game was not run beside any of this; nothing here is a
  comparison with it.

## Measured performance

Per frame, Goodsprings, ten creatures switched off for 25 s out of every 50
(five phases of 12 to 22 s, 723 to 1,179 frames each; medians, ms):

| | on | off | on | off | on |
|---|---|---|---|---|---|
| mechanics | 0.119 | 0.091 | 0.122 | 0.097 | 0.115 |
| physics | 0.100 | 0.075 | 0.098 | 0.082 | 0.098 |
| physics worker | 0.252 | 0.130 | 0.253 | 0.125 | 0.253 |
| update traversal | 0.319 | 0.238 | 0.337 | 0.232 | 0.361 |
| cull traversal | 1.022 | 0.883 | 1.041 | 0.848 | 1.132 |
| whole frame | 17.93 | 17.99 | 18.11 | 18.37 | 16.64 |

- About 0.4 ms a frame for the ten, 0.04 ms a creature. At the level of the
  whole frame (17 to 18 ms in this view, nearly all of it drawing the town)
  the difference is not visible.

Creation
- One creature with every file cached (Cheyenne switched off and on six
  times, the frame marked exactly by the actor counter): 15.3, 14.6, 10.6,
  10.3, 16.1 and 9.0 ms. One stands 5 ms above its neighbours; the other
  five are inside the spread of the frames round them. At most 5 ms.
- First appearance of a skeleton (the 44 gallery stations; the frame found
  by aligning the station times to the stats file with one offset, so an
  estimate): median 33 ms against a median frame of 17.6 ms, 90th
  percentile 60 ms, largest 98 ms (the human skeleton). It includes reading
  meshes and textures and
  opening every candidate kf, on the main thread, once per skeleton per
  session.

Navmesh
- Exterior: none. Every actor outdoors path-finds with one default agent
  size (`World::getPathfindingAgentBounds`); the debug log shows a single
  agent size in Goodsprings (576 tiles, 11.0 MB), so its creatures add no
  navmesh.
- Interior: one navmesh per distinct actor box. The saloon has five; the
  dog's adds 5 tiles to a total of 25 (1.82 MB), with no build work left
  after the first frame the stats file reports.

## Known deltas and follow-ups

Movement
- **Turns.** Creatures turn at the engine's rate (up to 450 degrees a
  second) and their turn sequences are never played: the character
  controller plays them for bipeds only. A dog pivots on the spot in 0.1 to
  0.3 s.
- **Long boxes.** A creature's physics body is a box as long as the animal.
  Turned on the spot beside a wall it ends up in the wall and is pushed out
  on its next step (the 11-unit jump above), and it rides up on low debris
  under any corner (the ant queen).
- **Path-finding size outdoors.** Every actor outdoors is routed as a
  man-sized agent, so a bighorner or a deathclaw is given routes it does not
  fit through. Upstream behaviour.
- **Tumbleweed** travels sideways (gait root along -X).
- **Do not walk:** LegionCreature (human skeleton; its gaits are under
  `locomotion/male`, where creature discovery does not look), the alien (its
  walk file has no root travel), the raven (no gait files). The FEV subject
  has no idle sequence among its files and stands in its bind pose.
- Flying creatures animate along the ground; the hover height is whatever
  the skeleton holds. No real flight.

Rendering
- Magenta: only on records the game never creates (the 17 Fallout 3
  leftovers and the unused alpha male deathclaw mesh; see the follow-up).
  Nothing to draw them with ships with New Vegas.
- Texture-transform controllers are not handled ("Unexpected texture
  controller NiTextureTransformController / BSRefractionStrengthController"
  in the log): securitron screens, the Mister Handy jet, Mr House's screen.
  On a securitron the static layer over the face is drawn one to one, as
  fine white specks, instead of stretched by the transform its file states
  (U scale 0.054, V scale -0.692).

Cost
- The first creature of each skeleton opens its animation files on the main
  thread: a hitch of 15 ms typically, up to 80 ms over a normal frame.

Out of scope, as the spec says
- Combat, death and ragdoll (creatures the game places dead stand), sounds,
  head tracking, swimming, loot, dialogue, levelled spawns against the real
  player level (a fixed level stands in).

Rig limits
- The engine's travel package ends by its own arrival tolerance before the
  rig's 30-unit radius for the slowest walkers (lakelurk, protectron,
  robobrain): their way out ended on the rig's time limit, not by arrival.

## Follow-up, 2026-11-24: magenta records and the green box on Victor's screen

Asked by the user when approving the report: "magenta creatures - like super
mutants - can't they be fixed?" and "screen of victor has green spot - that
should be fixed". **Not committed: waiting for approval.**

### Magenta: no creature the game places is affected

- Census, workspace `tools/createxcensus.py` over the creature meshes of
  every archive (base game and add-ons) and every master file:
  - 368 creature meshes; 34 name at least one texture no archive holds (58
    distinct textures).
  - 9 of the 34 are worn by no creature record. The other 25 are worn by 65
    records.
  - 62 of the 65 are never placed, are in no levelled list that is placed,
    and are named in no script source. They are Fallout 3's creatures, left
    in `FalloutNV.esm` without their textures: mirelurks, behemoths, Fawkes,
    the Broken Steel overlord, the Pitt trogs, the Outcast robots, the
    Enclave deathclaw.
  - The other 3 are robobrains (`CrRobobrain`, two Old World Blues
    experiment robobrains). Their missing file is `RoboBrain_em.dds`, an
    environment mask in a texture slot the renderer does not read yet;
    nothing on them is magenta.
- The super mutants New Vegas does use (Jacobstown, Black Mountain) have
  their textures and are in the close-ups above. The magenta ones in the
  gallery sheets are Fawkes, the behemoths and the Broken Steel overlord.
- **Correction: the alpha male deathclaw.** This report said five records
  use the magenta mesh "all reached through levelled lists". That was wrong.
  - The game ships two alpha male meshes. `deathclaw_alphamale.nif` names
    `deathclaw_AlphaMale.dds`, which is in no archive. `deathclaw_am_g.nif`
    names `deathclaw_AlphaMale1.dds`, which is.
  - Every alpha male the game places or lists wears the second one
    (`QJDeathclawAlphaMale`, the `VCrTier5DeathClawLarge02` set, the
    legendary deathclaw, the Lonesome Road and Old World Blues ones).
  - The records that wear the first (`CrDeathClawAlpha`, the four
    `VCrTier5DeathClawLarge01` records) are placed nowhere. The only list
    holding one, `EncWastelandNVTough`, is reached only through
    `LvlWastelandAllNV`, which is placed nowhere either.
- Nothing was changed for this. There is no file to draw these records
  with, and magenta is the engine's mark for a missing texture. With
  Fallout 3's texture archives on the data path they would presumably be
  textured; not tried.
- What the census cannot see: a record created by the console, and the
  order in which the game would resolve a file present in two archives
  (extraction kept the last one written).

### The green box: helper shapes the game does not draw

What was wrong
- The green bar on Victor's screen is a shape of its own,
  `Screen01Root:0` in `nvsecuritronvictorscreen01.nif`: a box of 10 units,
  32 vertices, no texture coordinates, no shader property, only a material
  of colour (0.055, 1.0, 0.008). It is the modelling tool's bone helper,
  exported as geometry. Every securitron screen part has one.
- It is not a securitron matter. Census of the base game's mesh archive,
  workspace `tools/nifnoshader.py`:
  - 49,709 triangle shapes; 1,014 have no shader property, own or
    inherited (no shape of the game inherits one).
  - 524 of those are distant terrain (`landscape/lod`), which the game
    draws with a material it makes in code.
  - 471, in 288 files, have no texturing property and no texture
    coordinates either: bone helpers (`Bone01:0`, `MTail2:0`), emitter
    volumes (`EmitterCenterAll:0`), furniture markers (`MarkerSource:0`,
    `ChairBoundary:0`). 463 carry a bare material, 8 nothing.
  - 19 carry a texturing property of the older games and one set of
    texture coordinates.
- Before the change the engine drew all of them, in their material's
  colour: the green box on every securitron face, eleven red boxes on the
  Nevada flag outside Doc Mitchell's house.

What it does now
- In a Fallout 3/New Vegas mesh (20.2.0.7, Bethesda version 34 or lower) a
  shape that neither carries nor inherits a shader property or a texturing
  property is not drawn (`components/nifosg/nifloader.cpp`). Each one is
  named in the log at verbose level.
- The 19 shapes with a texturing property are left as they were: what the
  game does with them is not established. A first form of the rule dropped
  them too; in the saloon that removed the floor shadow under the moonshine
  still, so it was narrowed.
- Distant terrain is not loaded through this path yet. Whatever loads it
  will have to exempt it from the rule; the comment at the rule says so.

What the rule rests on
- The data: the 471 shapes cannot be textured, and their colours are the
  modelling tool's (bright green, red, purple). Drawn, they would stand on
  every flag and across the Strip; the largest is a purple slab of
  1,017 by 1,380 units in `nv_mccarran-wallrubble.nif`.
- My knowledge of the original: Victor has no green box on his face there.
  I had no reference shot of the original to put beside ours, and no way to
  read the game's own code. That the game draws a shape only through its
  shader property is inferred, not read.

How it was tested
- Unit tests: 6 new in `NifOsgLoaderFO3UnshadedShapeTest`; the two that
  expect nothing drawn failed before the change. Full suites after it:
  `components-tests` 1,714 run, 1,699 pass, 8 skipped, the 7 known Euler
  failures; `openmw-tests` 582 of 582.
- Victor, `./play.sh --goodsprings-victor-screen` (camera 140 units from
  the screen):

  ![Victor's screen before and after](helper-victor-screen.jpg)

- Six securitron faces, the same stations of the gallery's part tour before
  (`filmstrip-gallery-parts`) and after (`filmstrip-gallery-unshaded`):

  ![Securitron faces before and after](helper-securitron-faces.jpg)

- The Nevada flag, `./play.sh --goodsprings-flag`:

  ![Nevada flag before and after](helper-flag.jpg)

- The 13 gallery stations that wear a mesh with such a shape (seven
  securitrons, Mr House, his computer, two protectrons, two trooper ghouls)
  were filmed again and looked at, one frame each, plus Primm Slim and the
  trooper ghouls side by side with the earlier film: nothing else is
  missing from them.
- Log of the final build: Goodsprings drops 14 shapes (11 on the flag, 3 on
  Victor); the Prospector Saloon drops none.

What the instruments could not see
- The gallery film and the securitron pairs were taken with the first form
  of the rule. For creature meshes the two forms drop the same shapes: all
  30 shader-less shapes in the 368 creature meshes carry a bare material.
  The Victor, flag and saloon shots are from the final build.
- The gallery film has 521 frames in 62 s (8.4 a second): the recorder
  dropped frames. One frame per station is what was looked at.
- The two "before" shots are 834 and 882 pixels wide, the "after" shots
  2,750: the window was being drawn reduced while another application was
  in use.
- Stills only. Nothing in this change moves.
- Cost was not measured. The rule runs once per shape when a mesh is first
  loaded, and what it removes is drawing work.

Seen while doing this, not investigated
- The Nevada flag's cloth hangs about a flag's length from its pole, in
  both builds (both halves of the picture above).
- With the box gone, the static layer on a securitron's screen shows as
  fine white specks: its texture transform is not applied (known deltas).

## Workspace tooling added

- `play.sh --crea-gallery`, `--saloon-dog`, `--saloon-dog-perf`,
  `--goodsprings-creatures`, `--goodsprings-victor`; rigs under `crealab/`.
- `crealab/gallery/stations.py` (station list from the ESM),
  `crealab/gallery/sheet.py` (tracer table, contact sheets, cut-outs along a
  walk, every frame round a transition).
- `tools/creacensus.py`, `tools/creakfcensus.py` (records and templates;
  what each kf file of a creature skeleton holds).
- Added with the follow-up: `tools/createxcensus.py` (creature meshes that
  name a texture no archive holds, who wears them, how they can enter the
  game), `tools/nifnoshader.py` (shapes without a shader property),
  `play.sh --goodsprings-victor-screen` and `--goodsprings-flag`; film
  `filmstrip-gallery-unshaded`.
- Films kept for this report, in workspace `screenshots/`:
  `filmstrip-gallery-walk`, `filmstrip-gallery-parts`, `filmstrip-dog-b`,
  `filmstrip-victor-a`, each with its `run.log`.
