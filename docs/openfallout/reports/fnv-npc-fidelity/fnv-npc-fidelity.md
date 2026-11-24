# FNV NPC fidelity: faces, hair, and sitting among real furniture

Branch `feature/fnv-npc-fidelity`. Status: **approved and committed
(`de8a3817cc`, `fd8e6b6c12`); pre-merge review done, its fixes committed on
top. Not merged, not pushed.** The review's findings are in
[Pre-merge review](#pre-merge-review) below; it changed the furniture code,
so its films supersede `saloon-g` as the final-build evidence.

## Where the project stood

The roadmap carried two items as done that were not:

- **"NPC appearance — 85%"** claimed FaceGen identity was in place. In the
  Prospector Saloon, Joe Cobb was pale with red lips, Trudy and the settler
  were bald, Sunny Smiles's hair hung in front of her face, Easy Pete was
  pale and had no hair under his hat, and Doc Mitchell's grey hair was teal.
- **Furniture use** was reported as reworked and measured. It was, on one
  chair in an empty room. At a bar stool the actor walked through the stool
  to reach it, sat a quarter turn off, and one booth exit had no animation.

Everything else on the roadmap was left as it is; these two were the visible
ones and the ones asked for.

## What was missing

Appearance
- An NPC's FaceGen coefficients are offsets from its **race's** face. They
  were applied alone, so every NPC far from the default face came out as the
  default face (Joe Cobb's skin: mean error 32 of 255, 2.8 once the race
  coefficients are added).
- The game never bakes the face texture into the skin. Its skin shader adds
  a per-NPC offset map on top (`SKIN2000.pso`); we baked a guess instead and
  the body got nothing, so heads and hands did not match.
- Head parts can re-texture their mesh (`HDPT` `MODS`, previously skipped):
  Joe Cobb's "Chin Scruff" is the goatee mesh wearing other textures.
- Hair meshes ship a "Hat" and a "NoHat" shape and their own shape basis per
  variant. Neither was handled, and the mesh optimiser merged the shapes
  away. 36 hair meshes also carry node rotations that only cancel if the
  nodes are left alone.
- Hair colour: the hair shader's formula (`SM3002.pso`) was not implemented,
  and hair vertex paint (a tint *weight*) was multiplied in as a colour. The
  second half was invisible on dark hair, which is why it survived the first
  round of checks in this very task and was only caught on Doc Mitchell.

Sitting
- A stool is not entered like a chair. Its marker stands *beside* it and the
  enter animation's root track carries the body round and onto it. The
  package ignored that track (it repositions the actor every frame, which
  switches the engine's root motion off) and walked the actor to the seat
  itself, through the stool and the bar.
- Two Gamebryo interpolator rules were missing: a keyed interpolator with no
  translation keys holds its own default translation (the stool loop's hip
  height), and a sequence that keys only the `NonAccum` rotation expects an
  identity root rotation (the stool loop's quarter turn).
- `chair_leftexit.kf` names its sequence `SpecialIdle_ChairLeftExit`, without
  the underscore the other seven have: "missing animation sitexitleft".
- Smooth movement keeps an actor moving for a third of a second after it is
  told to stop. The marker is closer to the furniture than that, the body
  touched the stool, and the physics lifted it on top.

## How it was implemented

Appearance (`components/facegen`, `components/esm4`, `components/nifosg`,
`apps/openmw/mwrender/esm4npcanimation.*`, `files/shaders/compatibility/bs/default.frag`)
- `FaceGen::combineCoefficients` adds race and NPC coefficients;
  `combineTextureCoefficients` stops at mode 29, the last one the game's own
  baked textures respond to (fitted against the shipped files).
- `EgtFile::createFaceGenMap` builds the offset map the shader expects
  (`128 + offset/2`); the skin shader adds it back. The body gets a flat map
  from the race's body basis. The DXT decoder and the bake path are gone.
- `ESM4::decodeAlternateTextures` reads `MODS`; head parts apply it per named
  shape. A part may be a list of parts (the "Grizzled Samurai" beard).
- Hair: the right variant shape is shown (headgear swaps NoHat for Hat),
  meshes with a shape basis skip the optimiser, hair/brow/beard node
  transforms are cleared, the shader gets a layer map and a `hairTint`
  uniform from `HCLR`, and hair shader properties now reach the material code
  so vertex paint is no longer used as a colour.

Sitting (`apps/openmw/mwmechanics/aiusefurniture.*`, `furnitureseats.*`,
`aiwander.cpp`, `components/nifosg`, `components/sceneutil/furnituremarkers.*`)
- `Animation::getRootTravel` exposes an animation group's root track. The
  package walks to the marker, turns to its heading, then moves the body
  along the enter track; the exit track brings it back. The seat spot is
  where the track ends, not a guessed offset.
- The walk to the marker is solid. It ends a stopping distance early and the
  result is judged at rest. A sphere swept ahead measures how far the body
  can go before it touches anything, and the walk stops short of that.
- Collision is off only while an enter or exit animation has the body, and
  while seated.
- A seat whose marker has no walkable ground within 40 units is not offered.
  A seat that could not be reached is taken out of use.
- An actor the content placed on such a seat (Doc Mitchell, by the bed) can
  still stand up: ground is looked for up to 96 units round the marker and a
  spot with a clear straight line is preferred.
- An approach that makes no headway for 3 s is given up.
- Loader: the two interpolator rules above, and the `chair_leftexit.kf` name.

Rigs and tools (workspace, outside the repo): `--stool-lab`, `--saloon-sit`,
`--saloon-office`, `--mitchell-follow`, and `OPENMW_FNV_SIT_SECONDS=<n>` to
shorten sits for filming.

## How it was tested

Unit tests
- `components-tests`: 1624 run, 1609 pass, 7 fail. The 7 are the
  `MiscToEulerAnglesZYXQuatTest` cases that fail on this machine without the
  change. `openmw-tests`: 560 pass.
- New or rewritten: FaceGen coefficients (8), basis paths (4), EGT map (11),
  alternate textures (7, including truncated and implausible input), hair
  material (2), keyless-translation rule (3), accumulation-root rule (4),
  furniture markers (3), seat geometry (14: enter track, way-off choice,
  swept-sphere travel).

In-engine, appearance
- Front and side shots of each saloon actor before and after, against
  original-game photos for Joe Cobb, Trudy, Easy Pete and Doc Mitchell.
  Sunny Smiles and the settler have no reference photo; the photo of a
  Goodsprings settler on hand is a different settler and is not used.

In-engine, sitting. Every film is the game window only, one frame per
100 ms asked.

| Film | Scenario | Frames (rate) | What it holds |
|---|---|---|---|
| `stool-c` | `--stool-lab` | 945 (9.9/s) | 3 full stool cycles, empty room |
| `saloon-c` | `--saloon-sit` | 994 (9.9/s) | 5 booth sits, left and right entries |
| `saloon-d` | `--saloon-sit` | 1243 (9.9/s) | booth, bar stool, office chair ×2 |
| `office-a` | `--saloon-office` | 1093 (9.9/s) | 7 office-chair sits |
| `saloon-e`, `-f` | `--saloon-sit` | 1491, 1493 | 22 sits, two actors |
| `saloon-g` | `--saloon-sit` | 1458 (9.7/s) | final build; 12 sits; tracer on Joe Cobb |
| `mitchell-b` | `--mitchell-rechair` | 995 (9.9/s) | Doc stands up from the bed-side chair |
| `mitchell-e` | `--mitchell-follow` | 1194 (9.9/s) | fireplace chair ×2, living-room seats |

- Stepped through at 100 ms: one stool-lab cycle (the other two end on the
  same coordinates in the log), a booth sit-down and stand-up, the bar-stool
  dismount, an office-chair sit-down, Doc's bed-side stand-up, the fireplace
  sit-down. At 200 ms: the bar-stool mount, the office-chair stand-up.
- Final build, `saloon-g`: 12 sits started 0.4 to 7.3 units from their
  marker. The tracer (13,514 samples, 76 Hz, Joe Cobb only) found no
  off-floor episode and no speed burst in 178 s.
- Defects the films and traces found, all fixed above:
  - an office-chair sit that began 30 units from its marker. One frame's
    travel over its duration read as twice the real speed and ended the walk
    early. Stops went from 0–14 units off the marker to 0–9.
  - Joe Cobb walking on the spot for 30 s behind the settler who stands in
    the aisle. On the final build the same blockage is given up (twice,
    Trudy, from the log).
  - Doc Mitchell never standing up: the 40-unit rule had no ground for him.
  - the fireplace chair starting 35 units out: the sweep saw the hearth and
    stopped at once. It now walks to 15–21 units, which is as close as a
    body fits.

What the instruments could not see
- The camera follows one actor. The second actor's sits are in the log, on
  film only when they cross the frame.
- In `saloon-d` the camera was inside a wall while in the office. That is
  where the 30-unit defect happened; it was found from the trace and
  re-filmed with an overhead camera (`office-a`).
- The 3 s give-up was read from the log, not watched. (Watched since, in
  the review: `saloon-h`.)
- Per-run logs are overwritten by the next launch. Only `saloon-g` has its
  log kept beside the film; the other numbers were read at the time.
- Not exercised: back-entry chairs, a start-seated actor with no ground
  within 96 units, female, child and "fast" sit variants.

## Performance

Measured in the review, on the final build: the saloon cast with two actors
using furniture, 10,303 frames over 181 s, window capture running
(`OPENMW_OSG_STATS_LIST=times`, summarised by workspace `tools/osgstats.py`).

| Timer, ms per frame | median | p95 | p99 | max |
|---|---|---|---|---|
| whole frame | 16.81 | 24.90 | 31.52 | 97.82 |
| mechanics (all AI and animation control) | 0.135 | 0.211 | 0.270 | 0.442 |
| physics | 0.037 | 0.070 | 0.087 | 0.160 |
| physics worker | 0.077 | 0.168 | 0.272 | 3.067 |
| cull | 0.879 | 1.187 | 1.808 | 3.108 |
| draw | 14.98 | 22.48 | 28.21 | 41.22 |

- Per frame: the furniture package is inside "mechanics". Its worst frame,
  stand-up search included (now at most 36 navmesh lookups, and rays only
  until the first clear spot), is 0.44 ms, 2.6% of a frame.
- Creation: the rig switched Joe Cobb off and on eight times. The frame he
  came back in took 41.8 to 96.1 ms (median 49), every file already loaded
  once.
  - A 1 ms sampling profile over seven rebuilds: 73 samples in
    `Scene::addObjectToScene`, 53 of them (73%) reading and inflating the
    FaceGen `.egt`/`.egm` files out of the archive, 6 (8%) computing the
    offset map, 4 in physics.
  - The FaceGen file cache drops a file 5 s after loading it, because only
    the cache holds it. A cell's cast loads inside that window and shares
    the files; an NPC enabled later reads them again. Not fixed (follow-up).
- No before/after against `master`: it has neither FaceGen textures nor the
  furniture package to compare with.
- Meshes with a shape basis are no longer optimised (heads and hair only).

## Screenshots

Faces before, after, and the original game:

![faces](2026-11-21-fnv-npc-fidelity-faces-before-after.jpg)

![Easy Pete and Doc Mitchell](2026-11-21-fnv-npc-fidelity-pete-doc-before-after.jpg)

(Easy Pete's "before" is the September shot from the locomotion milestone;
Doc Mitchell's "before" and "after" are crops from film frames, hence the
crosshair.)

Bar stool, empty room (`stool-c`): mount and dismount.

![stool lab mount](2026-11-21-fnv-npc-fidelity-stool-lab-enter.jpg)
![stool lab dismount](2026-11-21-fnv-npc-fidelity-stool-lab-exit.jpg)

Bar stool at the saloon's bar (`saloon-d`): mount at 200 ms, seated, dismount
at 100 ms.

![saloon stool mount](2026-11-21-fnv-npc-fidelity-saloon-stool-enter.jpg)
![saloon stool seated](2026-11-21-fnv-npc-fidelity-saloon-stool-seated.jpg)
![saloon stool dismount](2026-11-21-fnv-npc-fidelity-saloon-stool-exit.jpg)

Booth (`saloon-c`), 100 ms:

![booth sit-down](2026-11-21-fnv-npc-fidelity-saloon-booth-enter.jpg)
![booth stand-up](2026-11-21-fnv-npc-fidelity-saloon-booth-exit.jpg)

Office chair from above (`office-a`, brightened):

![office chair sit-down](2026-11-21-fnv-npc-fidelity-office-chair-enter.jpg)
![office chair stand-up](2026-11-21-fnv-npc-fidelity-office-chair-exit.jpg)

Doc Mitchell: standing up from the chair by the bed (`mitchell-b`), and
sitting down at the fireplace (`mitchell-e`), 100 ms:

![bed-side stand-up](2026-11-21-fnv-npc-fidelity-mitchell-bedside-standup.jpg)
![fireplace sit-down](2026-11-21-fnv-npc-fidelity-mitchell-fireplace-enter.jpg)

The blocked aisle before the give-up existed (`saloon-e`, 5 s apart):

![blocked aisle](2026-11-21-fnv-npc-fidelity-saloon-blocked-aisle.jpg)

## Pre-merge review

Done 2026-11-21, after approval. Two reviewers read the diff against
`master` independently (appearance, furniture); each finding was checked
against the code or the game's data before anything was changed.

Appearance: no defect confirmed, no cached template mutated.
- Open questions, settled on FalloutNV's own files:
  - all 154 hair-shader shapes carry the specular flag, none has vertex
    alpha below 1, all are rigid;
  - 26 `HDPT` records carry alternate textures (31 entries), all on rigid
    shapes; no texture set leaves empty a slot the mesh fills.
- 6 loader tests added for the skin and hair texture roles.

Furniture: 13 findings.

| # | Finding | Outcome |
|---|---|---|
| 1, 2 | A dead actor, or one whose package a script removed, kept its seat and stayed out of collision | Fixed: a claim counts only while its holder can hold it; a body left out of collision is put back on the ground |
| 3 | Another package taking over left the body inside the furniture | Fixed: put on the nearest walkable ground |
| 4 | Only the seated stage noticed a teleport | Fixed: every stage from the turn to the walk-off |
| 5 | The first ground spot found was used without a clearance test | Fixed: tested like the others |
| 6 | Actors across a cell border were not seen | Fixed: same worldspace, not same cell |
| 7 | Every seat holder was ignored as an obstacle, walking ones too | Fixed: only those actually out of collision |
| 8 | The last stretch assumed full walking speed | Fixed: the approach's measured speed is handed over |
| 9 | Package state and the collision switch are not saved | Not fixed; known delta |
| 10 | The keyless-translation rule could move a mesh | Checked on all 14,853 vanilla meshes: of 1,641 keyed controllers without translation keys, 1 has a default that differs from its node (`traps/babycarriagehulk01.nif`), and no record uses that mesh |
| 11 | Turn tolerance | Left; turns are on film |
| 12 | Up to 216 rays cast before choosing a way off | Fixed: nearest first, stops at the first clear spot |
| 13 | No tests on the walk logic | Partly: way-off choice, speed sampler, stopping distance, seat claims are pure and tested |

Re-filming the fixes found four more things. None came from reading.

1. **Doc Mitchell's bed-side stand-up** (`--mitchell-roam`, a new scenario:
   the rechair rigs teleport him mid stand-up, which the package now gives
   way to).
   - `mitchell-h`: collision came back under a body in mid-stride. One frame
     moved him 5.27 units (329 units/s; a walk is 85), the next four none.
     Fix: stop, then hand back.
   - `mitchell-i`: at rest 2.8 units short of the nearest walkable ground,
     overlapping the chair, he was lifted 32 units onto it for 4.56 s.
     Fix: walk 16 units past the edge of the ground where it carries on and
     the way is clear.
   - `mitchell-j`, final: no off-floor episode, no speed burst (8,869
     samples, 70 s). Largest single-frame move 6.68 units, over an 81 ms
     frame.

   ![before](2026-11-21-fnv-npc-fidelity-review-bedside-before.jpg)
   ![after](2026-11-21-fnv-npc-fidelity-review-bedside-after.jpg)

2. **Coming back into the scene while on a seat** (`--saloon-perf`, new:
   switches Joe Cobb off for 2 s every 23 s).
   - `perf-a`: he came back exactly 20 units above the seat, for 1.5 s on a
     booth and for the whole 10 s sit on a bar stool.
   - Cause: every actor new to the scene is dropped from 20 units up. With
     collision off there is no drop. Leaving a cell and coming back takes
     the same path.
   - Fix: an actor the package holds is left where the package put it. A
     seat is also given up only by its holder, and a returning actor checks
     it still has it (9 tests).
   - `perf-b`, final: 8 switches (seated ×2, mid-mount, mid-dismount,
     standing ×4). No off-floor episode, no speed burst (10,104 samples,
     195 s). He reappears seated; the first frame shows an unposed body.

   ![before](2026-11-21-fnv-npc-fidelity-review-reenable-before.jpg)
   ![after](2026-11-21-fnv-npc-fidelity-review-reenable-after.jpg)

3. **The give-up, watched** (`saloon-h`, twice). Joe Cobb walks up behind
   the settler standing in the aisle, stops, gives up after 3 s, and 6 s
   later takes another seat. Not changed.

   ![give-up](2026-11-21-fnv-npc-fidelity-review-aisle-giveup.jpg)

4. **A step over a bar stool's foot ring** (`perf-a`, once). Passing 38 to
   41 units from a stool, Joe Cobb walked 37 units at 15 units above the
   floor (0.32 s).
   - His height was the ring's top (3470.85, by ray) plus the 1.00 an actor
     stands above any surface.
   - The engine's actors are boxes (corner reach 28.6 units) that step onto
     anything under 34 units. Passing 4 to 8 units further out (`saloon-i`,
     `perf-b`) he stayed on the floor.
   - Not fixed: it is the physics shape, not this feature.

   ![foot ring](2026-11-21-fnv-npc-fidelity-review-stool-ring.jpg)

Final-build films (window only, 100 ms asked):

| Film | Scenario | Frames (rate) | What it holds |
|---|---|---|---|
| `saloon-i` | `--saloon-sit` | 1491 (9.9/s) | 12 sits 0.5 to 7.5 units off the marker, 12 stand-ups, no give-up |
| `mitchell-j` | `--mitchell-roam` | 484 (9.7/s) | the bed-side stand-up and walk-off |
| `perf-b` | `--saloon-perf` | 1691 (9.9/s) | 8 switches off and on, 13 sits |

- Stepped through at 100 ms: a booth sit-down (`saloon-h`), the sit that
  began 7.5 units off and a stand-up with a walk-off (`saloon-i`), the
  bed-side stand-up on each build, both re-entries.

  ![walk-off](2026-11-21-fnv-npc-fidelity-review-walkoff.jpg)

- Tracer on `saloon-i`: 12,854 samples, 76 Hz, no off-floor episode, no
  speed burst.
- Tests: `openmw-tests` 582 pass (560 before the review). `components-tests`
  1,630 run, 1,615 pass, 7 fail as before.

What the review could not see
- The tracer follows one actor. Trudy's sits are in the logs only.
- Leaving and re-entering the cell was not run; switching the actor off and
  on stands in for it.
- One sample each of mid-mount and mid-dismount re-entry.
- A seat lost to someone else while away never happened on film; that path
  has unit tests only.
- Still without tests: the stage machine itself, `Animation::getRootTravel`,
  alternate textures at loader level, the optimiser skip, NPC assembly
  leaving templates untouched.

## Follow-up, 2026-11-24: women walked a quarter turn off

Reported by the user after the review: "Trudy still walks sideways like a
crab throughout all the tests". The review above missed it. Every film of
the milestone had the camera and the tracer on a man (Joe Cobb, Doc
Mitchell); Trudy only crossed the background. **Approved by the user on
2026-11-24 and committed by itself on `feature/fnv-creatures`** (the branch
cut from this one's tip), ahead of the creature work.

What was wrong

- `./play.sh --saloon-trudy` (new: the saloon rig with the tracer on Trudy
  and the camera under the ceiling, looking down) and 90 s of film
  (`filmstrip-trudy-a`, 695 frames, 7.7 a second achieved; 12,142 engine
  frames traced). In engine terms she walked straight: over 3,543 frames of
  `walkforward` the direction of travel was 0.0° (median) off her heading.
  In the frames her body faced a quarter turn to the right of both.

  ![before](crabwalk-before.png)

- The cause is in the data, not in her. The human skeleton rests with a 90°
  turn on the accumulation root `Bip01` and none on its child
  `Bip01 NonAccum`. No sequence plays that way round. A survey of all 2,484
  sequences under `meshes/characters` (workspace `tools/kfrootcensus.py`,
  numbers below) shows the game's own convention: the root carries the actor's
  heading and nothing else, and the child states the body's turn against it.

  | what the sequence says of rotation | sequences |
  | --- | --- |
  | root: no block at all | 1,692 |
  | root: a constant, identity | 781 |
  | root: a constant, the rest quarter turn (four holster files, no child block) | 4 |
  | root: keys (first-person equip files) | 5 |
  | root: a block that marks rotation unused | 2 |
  | child: a constant beside a track without rotation keys | 1,433 (about 90° in the third-person set) |
  | child: keys | 1,021 |

- The loader had two rules that only agree by coincidence. It kept the
  root's rest quarter turn and dropped the child's constant (the furniture
  milestone tried honouring the constant, got a half turn, and concluded
  constants belong to the root only). That works for `mtidle.kf` and the
  men's gaits, which are plain keyframe tracks. The women's gaits
  (`locomotion/female/mt*.kf`) are compressed B-splines: the root's
  identity was pinned, as the chair animations need, the child's 91°
  constant was still dropped, and the two together are a quarter turn short.

What changed

- `components/nifosg/controller.*`: a track of a sequence holds the
  constant stored beside it for any channel it has no keys or spline data
  for, on every bone (Gamebryo evaluates a track into the interpolator's
  own transform and applies what of it is valid). Before: translation only
  for keyframe tracks, and B-spline constants only on the root.
  The controllers a model file carries for its own nodes are left as they
  were; their defaults have not been surveyed.
- `components/nifosg/nifloader.cpp`: a sequence whose child states a
  rotation, by keys or by a constant, gets the root at identity whatever
  the root's own block says; a sequence that leaves the child alone leaves
  the rest pair alone; rotation keys on the root are kept.
- No change to the furniture package or its heading steps. The chair and
  stool sequences already keyed the turn on the child.
- Side effect, intended: the men's walk now takes its turn from the file
  (87.5°) instead of the rest pose (90°), so a walking man's body is turned
  2.5° from where it was. The standing idle is 90° either way.

How it was tested

- Unit tests, written first: 13 new or rewritten in
  `testkeyframeloader.cpp` and `testkeyframecontroller.cpp` (the women's
  gait as two B-spline blocks, the men's as keyless keyframe tracks, the
  holster case, a keyed root, an ordinary bone, the "unused" sentinel on
  each). `components-tests`: 1,682 pass, the same 7 Euler failures;
  `openmw-tests`: 582 pass.
- Film `filmstrip-trudy-b`, 100 s, 973 frames (9.7 a second), 8,683 engine
  frames traced. It holds seven walks; all seven were looked at, five
  frames each, against the heading the trace gives for that frame. She
  faces the way she travels in all of them.

  ![after](crabwalk-after.png)

- The same film holds a stool exit, three chair sit-downs and three
  stand-ups by her. One sit-down (frames 222-257) and one stand-up (frames
  318-353) were stepped through frame by frame: turn at the marker, side
  step into the booth, seated facing the table, out again and standing
  clear, no jump at any handover.
- Film `filmstrip-saloon-k`, 100 s, 942 frames, the usual aisle camera on
  Joe Cobb: one walk down the aisle, turn, sit-down (frames 120-161) stepped
  through. Unchanged to the eye.

What the instrument could not see

- The window capture drops frames when little changes; `saloon-k` has a
  1.4 s hole between frames 144 and 145, in the middle of Joe's turn at the
  marker.
- Only Trudy among the women was filmed. The fix is in the file every
  woman's gait comes from, so it is expected to hold for the others; it was
  not looked at.
- Doc Mitchell's house was not filmed again.
- The other five sits and stand-ups in `trudy-b` were not stepped through.

Seen on the way, not fixed

- In `saloon-k` Joe Cobb stood 47 units above the floor for 1.3 s
  (trace t = 82.9 to 84.2 s, frame 655): walking past the stool at
  (-302, -72) his collision box caught it, he was carried up to the height
  of its seat with only a corner of the box over it, and to the eye he hung
  in the air behind a settler. This is the stool delta below, and worse
  than it was recorded: seat height, not foot ring, and over a second.
  The animation change cannot have caused it (same path, same physics),
  but it is now on film.

## Known remaining deltas

- The quick pivot at the start of a booth sit is the game's own data (83° in
  the first 0.2 s of `chair_rightenter.kf`), not a defect.
- On a stool the pelvis sits 6 units forward of the cushion centre, as the
  animation is authored.
- A sit can still start up to 21 units from a marker the body cannot reach
  (the fireplace chair); the difference is blended over the first 40% of the
  enter animation.
- Doc's bed-side chair is not offered for sitting again once he has left it:
  its marker is 66 units from walkable ground.
- An NPC blocked by a standing NPC gives up after 3 s; it does not walk
  round. One actor at a time fits the saloon's aisle.
- Saving while an NPC is on a seat: the package's stage and the collision
  switch are not in the save.
- An NPC passing close to a bar stool can step onto its foot ring for a
  third of a second (review item 4). On 2026-11-24 one was filmed carried
  up to seat height for 1.3 s (see the follow-up above).
- An NPC that comes back into the scene on a seat shows an unposed body for
  one frame.
- An NPC enabled on its own costs 42 to 96 ms, most of it re-reading FaceGen
  files (see Performance).
- Faces are darker than the reference photos, which are lit dialogue
  close-ups. Not investigated.
- Not done: skin subsurface slot, the second FaceGen detail map, the
  `Specular` shader flag for FO3/FNV shapes (still always on), race height
  scale, skirt, child, fast and no-lean sit variants, the doctor's-chair
  exit.
