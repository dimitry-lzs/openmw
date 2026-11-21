# FNV NPC fidelity: faces, hair, and sitting among real furniture

Branch `feature/fnv-npc-fidelity`. Status: **not committed, awaiting review of
this report.** The pre-merge review pass (step 6 of the workflow) has not been
done yet.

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
- The 3 s give-up was read from the log, not watched.
- Per-run logs are overwritten by the next launch. Only `saloon-g` has its
  log kept beside the film; the other numbers were read at the time.
- Not exercised: back-entry chairs, a start-seated actor with no ground
  within 96 units, female, child and "fast" sit variants.

## Performance

- Not measured in isolation; no before/after numbers.
- Per frame: one sphere sweep while an actor walks the last stretch (under a
  second per sit), one root-track lookup while an enter or exit plays.
- Once per stand-up from a seat with no ground at its marker: up to 36
  navmesh lookups and 216 rays.
- NPC creation: one offset map per head and one per body replace the
  full-resolution texture bake. Meshes with a shape basis are no longer
  optimised (heads and hair only).
- Observed, not a benchmark: the saloon ran at a mean 76 frames per second
  with the capture running.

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
- Faces are darker than the reference photos, which are lit dialogue
  close-ups. Not investigated.
- Not done: skin subsurface slot, the second FaceGen detail map, the
  `Specular` shader flag for FO3/FNV shapes (still always on), race height
  scale, skirt, child, fast and no-lean sit variants, the doctor's-chair
  exit.
