# NeonDrift — project continuation notes

Last updated: 2026-12-31
Working branch: `audio`
Base HEAD for this effect update: `fc2bfa1b5be3a1926538ec69cfd45fde9c62d63d`

## Current scope

This branch is moving from the asset/audio staging foundation to a small playable mobile drift prototype.

## Asset pipeline status

- Root archive `kenney_car-kit.zip` contains `Models/GLB format/hatchback-sports.glb`.
- The GLB references `Textures/colormap.png`; the archive contains the colormap under `Models/FBX format/Textures/colormap.png`.
- `scripts/stage_assets.sh` extracts both files byte-for-byte to:
  - `app/src/main/assets/models/hatchback-sports.glb`
  - `app/src/main/assets/models/Textures/colormap.png`
- The script validates GLB and PNG signatures and logs the model image URI and UV attributes.
- Root archive `mobile-controls-1.0.zip` is extracted into `app/src/main/assets/ui/mobile_controls/`; its 1,435-file manifest is at `ui/mobile_controls_manifest.txt`. Its included `License.txt` identifies Kenney Mobile Controls 1.0 as CC0.
- The GLB loader now stores UV0 values and decodes PNG image bytes via stb_image v2.34. OpenGL texture upload and visible model rendering are implemented in the native loop.
- Mobile controls are layered as Android touch buttons over GameActivity and use native input state. The five buttons use Kenney `Sprites/Style F/Default/` assets: `direction_left.png`, `direction_right.png`, `button_circle.png` (GAS), `button_square.png` (BRAKE), and `button_hexagon.png` (DRIFT). PNG sprites are scaled to density-aware 42 dp icons.

## Touch input and vehicle model

- Five touch actions: steer left, steer right, throttle, brake, and handbrake/drift.
- Native physics currently uses forward acceleration, rolling drag, braking, speed-limited bicycle-style yaw, a handbrake yaw boost, drift-angle smoothing, and lateral slip movement.
- Tire squeal is driven by the calculated skid amount; engine layers follow normalized speed; drift music crossfades in when the skid threshold is reached.
- Treat this as a prototype handling model, not a tuned or validated simulation. Test steering response, reverse/brake semantics, wheel rotation, model orientation/scale, and texture UV alignment on a device.

## Audio and attribution

- `tires_squal_loop.wav`: “Car tire squeal skid loop” by audible-edge (Tom Haigh), OpenGameArt, CC-BY 3.0. Original audio remains unchanged.
- `sfx kart game.mp3`: uploaded by Scribe, believed to be the SuperTuxKart effects pack and credited CC0 per its OpenGameArt page. Packaged as an unmodified source bank, not auto-played as a single effect. Do not activate individual sounds until their boundaries/content have been identified.
- Kenney Car Kit and Kenney Mobile Controls: CC0 1.0.
- MintoDog and domasx2 audio sources remain copied/extracted without audio edits.

## Build verification and known caveats

- Prior baseline CI for SHA `5373b233` succeeded for both `arm64-v8a` and `armeabi-v7a`.
- Diagnostic CI exposed two staging-script issues, both corrected. The cleaned staging step now completes and identifies the Kenney GLB/colormap plus the Kenney mobile controls archive.
- Native/Java compilation completed successfully on the earlier diagnostic run for both `arm64-v8a` and `armeabi-v7a`; its APK asset verification step was too brittle and has been replaced by a ZIP-based check for every APK.
- The current acceptance gate is the rerun on the latest branch head. It must prove the GLB, colormap PNG, and mobile-controls manifest are inside each APK.
- CI build success proves compilation/package checks only. It does not replace physical-device checks for touch layout, texture orientation, frame pacing, audio, or handling.
- The SFX collection remains non-autoplay by design. Race countdown remains silent because there is no countdown-named source cue in the jingle archive.

## Next continuation steps

1. Confirm the latest Style F sprite UI compiles and recheck APK asset paths on the newest branch head.
2. Validate texture UV orientation, car facing/scale, overlay placement, and multitouch behavior on an Android device.
3. Tune handling with grip, counter-steer, drift transitions, and the tire-squeal threshold after hands-on testing.
4. Keep Scribe's SuperTuxKart sound-effects MP3 as a non-autoplay source bank until individual clips are identified and mapped; never play the whole MP3 as one effect.


## Roadmap continuation — 2026-12-31

### Stage 1: handling, touch semantics, and drift feedback
- [x] Keep existing asset-backed touch sprites; reuse button_square.png for reverse and button_hexagon.png for BRAKE/drift.
- [x] Separate vehicle world velocity from body yaw; add lateral grip loss, handbrake grip reduction, reverse, body roll, and drift-aware camera roll.
- [x] Connect rear-wheel skid strips continuously between consecutive wheel contact samples; use the same points for drift smoke.
- [x] Add light collision sparks and improve smoke particle size/lifetime.
- [x] Fix vehicle-picker nested scrolling.
- [x] Android CI run #88 passes for the Stage 1 handling/effects revision on the current branch.
- [ ] Device handling, camera feel, and visual tuning still require Android hardware.

### Stage 2: drift effects, map set, and collision
- [x] Build a 256-particle typed effects pool for layered smoke, tire dust, and separate collision sparks; keep GLES compute and CPU fallback behavior aligned.
- [x] Emit smoke/dust from the selected model's rear-wheel contact points, matching the continuous tire-mark strips.
- [ ] Device visual/performance tuning is pending; smoke is a layered sprite volume approximation, not ray-marched volumetrics.
- [x] Inventory nested archives in root assetpack.zip and identify suitable GLBs/textures without bundling unused kit content.
- [x] Extract and stage only selected GLB/texture assets from City Kit Commercial, Industrial, Roads, and Suburban (CI run #103 verified APK packaging).
- [x] Add a persistent map selector for Infinity Flat Sandbox, Race Map, and Infinity Procedural Generation Sandbox in both the main menu and in-game HUD.
- [x] Keep the supplied race circuit, compose an initial City Kit sandbox block, and use the available roundabout tile as a drift-parking substitute; add map-aware collision for the race road surface and city props.
- [x] Tie race-map collision to extracted upward-facing road triangles and a nine-point footprint calculated from the selected vehicle's actual geometry.
- [x] Derive City Kit prop collision boxes from placed GLB geometry and use the selected vehicle footprint for obstacle overlap tests.

### Stage 3: modes and progression
- [x] Free Roam, 60-second Time Attack drift challenge, and endless Drift Score with a live combo multiplier.
- [x] Add a 5,000-point drift mission target with live progress, completion, and Time Attack timeout result in the HUD.
- [x] Persist local best drift score and coin balance; award one coin per 2,500 earned points per run.
- [ ] Add circuit checkpoints, lap time records, and best-lap ghost replay.
- [ ] Build garage customization: paint, wheels, underglow, handling upgrades, and saved upgrade state.

### Stage 4: city life, graphics, and UI
- [ ] NPC traffic, physical cones/tires, traffic lights, neon signs.
- [ ] Sunset/night sky, street/headlights, lit windows, wet-road reflections, bloom/color grading, and rain option.
- [ ] Neon menu/HUD, speedometer, minimap, combo, pause/settings, and credits; preserve existing settings and touch modes.

### Stage 5: audio polish
- [ ] Keep speed-linked engine and drift-angle tire squeal; wire collision cues, countdown, and music events when appropriate licensed cues are available.

Asset inventory:
- assetpack.zip is present at repository root and contains four nested archives: City Kit Commercial 2.1, Industrial 2.0, Roads, and Suburban 2.0.
- Roads GLBs include road straights/curves/intersections, construction barriers and cones, traffic-light objects, and street-light fixtures. City Kit GLBs include commercial/industrial/suburban buildings.
- The archive does not contain a ready-made finished city or drift-parking map; these layouts must be composed from the kit pieces and procedural road/ground geometry.


## Continuation update — 2026-12-31

- Branch head before this update: `d9b00c0907ef47cfef3032bde1f5ad2db906517a`.
- GitHub Actions run #88 is green; both Android ABI builds and the repository's APK asset checks passed.
- Stage 1 implementation is already present in this branch; do not replace it when continuing.
- This commit adds a deterministic CI inventory for nested archives in `assetpack.zip`. It records GLB and texture paths so the next map stage can select a small, deliberate runtime asset set instead of copying all commercial kit files into the APK.
- Device-level validation remains outstanding.



## Stage 2A — City Kit asset pipeline

- [x] Confirmed the root assetpack.zip contains commercial, industrial, roads, and suburban City Kit archives.
- [x] The staging script extracts a compact selection of GLB assets, one shared GLB colormap per pack, and the supplied license files without unpacking the full source collection into the APK.
- [x] CI verifies selected City Kit GLB signatures, textures, and the manifest in every debug APK.
- [x] Runtime City Kit composition, the three-map selector, race road-surface collision, and city-prop collision are implemented in Stage 2C; the runtime patch awaits its build gate.

Selected assets are staged under app/src/main/assets/citykit/: commercial buildings, industrial building/container, road straight/crossroad/roundabout, cones, barriers, traffic light, street light, suburban building/trees/fence. The source archive stays at repository root and is not packaged into the APK.


## Map asset staging cleanup — 2026-12-31

- Rebuilt scripts/stage_assets.sh from the last clean baseline and consolidated City Kit staging into one deterministic block. This removes repeated nested-archive inventory/staging fragments that had accumulated in the prior script revision.
- The script extracts only the selected commercial, industrial, roads, and suburban GLBs, their per-pack colormaps, and each supplied license notice. It also writes citykit_manifest.txt and map_pack_inventory.txt for CI artifacts.


## City Kit staging repair — 2026-12-31

- Replaced duplicated/corrupted City Kit staging fragments with one clean, deterministic extraction block based on the last clean asset-stage baseline.
- The script keeps only the selected GLBs, the matching per-kit colormaps, and each pack's license notice; assetpack.zip itself is not copied into the APK.
- The latest failed CI was caused by a shell syntax error in the staging script; this commit is intended to clear that gate before runtime map work continues.


## Stage 2B — drift feedback pass

- [x] Expand the particle pool to 256 entries and carry a typed effect channel in each particle record.
- [x] Layer two soft smoke puffs per rear wheel and emit a separate low dust layer from the same wheel-contact positions used by tire marks.
- [x] Keep collision sparks visually separate from smoke and dust.
- [x] Apply the same effect-specific gravity/drag in GLES compute and CPU fallback paths.
- [ ] CI verification of this effects change is pending.
- [ ] Real-device visual and frame-time tuning remains required.


## Stage 2C — three maps and collision — 2026-12-31

- [x] Add persistent main-menu and in-game map selection for Infinity Flat Sandbox, Race Map, and Infinity Procedural Generation Sandbox.
- [x] Flat Sandbox keeps the floor centered beneath the player and uses effectively unbounded world limits.
- [x] Race Map loads the supplied `low_poly_race_track.glb`, filters oversized decorative Plane meshes, and normalizes the track and vehicle scale together.
- [x] Extract upward-facing drivable triangles from the transformed Race Map mesh. During swept fixed-step movement, test the vehicle center and four oriented footprint corners against the actual road surface.
- [x] Move the default race spawn to a broad straight section and validate it against the extracted road triangles at map load.
- [x] Compose an initial City Kit district from the staged road, commercial, industrial, suburban, lighting, traffic-light, cone, barrier, and fence models.
- [x] Add static obstacle collision boxes and a bounded play region for the initial city block.
- [x] Preserve the latest 256-particle typed smoke/dust/spark system, continuous rear-wheel marks, and all existing touch, audio, graphics, vehicle selection, and settings behavior.
- [x] Build/packaging CI for the combined map runtime and smoke update is green (run #96).
- [ ] Physical Android-device validation remains required for model scale, road placement, spawn correctness, collision feel, renderer memory, and frame pacing.

Known asset substitution:
- The provided City Kit archives do not contain a dedicated drift-parking map. The available Roads Kit roundabout tile is used as the first drift-practice pad.
- The city is an initial deterministic block assembled from kit pieces, not yet a fully infinite seeded city generator. NPC traffic and dynamic prop physics are later roadmap stages.


## Stage 2C build-gate repair — 2026-12-31
- CI run #97 reached native compilation and failed because two extra raw-string closing delimiters were introduced while merging the latest particle compute and draw shader blocks into the map runtime. The City Kit staging step had already passed.
- Removed only the duplicate delimiters; shader contents, map logic, typed 256-particle smoke/dust/spark logic, and existing runtime features remain unchanged.
- A corrected build gate is required before Stage 3 work begins.


## Stage 2 build repair — 2026-12-31

- The first combined map/typed-particle build exposed ambiguous raw-string boundaries in the three new shader source literals. Each literal now uses a distinct C++ raw-string delimiter (`ND_COMPUTE`, `ND_PARTICLE_VERTEX`, `ND_PARTICLE_FRAGMENT`) to make the boundaries unambiguous.
- The map and particle feature code is unchanged by this compile repair; rerun both Android ABI builds and package checks before starting Stage 3.


### C++ raw-string delimiter length correction
- Shortened the new particle shader delimiters to `ND_PV` and `ND_PF`; C++ raw-string delimiters are limited to 16 characters. The compute shader keeps the valid `ND_COMPUTE` delimiter.


## Stage 3A — drive modes, score loop, and saved rewards

- [x] Add Free Roam, a 60-second Time Attack drift challenge, and endless Drift Score mode, with persistent main-menu selection and an in-game MODE selector.
- [x] Add drift scoring from speed, slip quality, tire feedback, and combo multiplier; combo builds during maintained drift and decays after a grace window.
- [x] Add live speed/score/combo/time HUD, 2,500-point challenge target, locally saved best drift score, and saved coin balance with one coin per 2,500 earned points per run.
- [ ] Circuit start/finish checkpoints, lap timing, and ghost-lap replay remain Stage 3 follow-up work; the current Time Attack is a 60-second score challenge, not a full lap trial.
- [ ] Garage custom paint/rims/neon, handling upgrades, and multi-step missions remain outstanding.


## Stage 2C — model-aligned collision and drift parking

- [x] CI run #96 is green after the 256-particle smoke/dust/spark update (both ABIs, JNI export, and packaged assets).
- [x] Race collision now measures the currently selected car's transformed GLB geometry and tests its centre, four corners, and four edge midpoints against road-surface triangles.
- [x] Race spawn direction corrected: the former heading kept the car centre on the asphalt but put body corners outside the track. The new heading is checked against the complete selected-car footprint.
- [x] City obstacle collision bounds now come from the same placed GLB geometry used for rendering, instead of guessed generic boxes. Road tiles remain driveable.
- [x] City Kit road tiles are connected edge-to-edge, buildings and urban props are scaled up, and a cone/barrier slalom plus procedural parking-bay markings form the initial drift-parking area.
- [ ] Physical Android-device visual/collision checks remain outstanding; CI verifies compilation and asset packaging, not gameplay feel.


## Stage 3A mission objective — 2026-12-31

- Drift Score now presents a clear 5,000-point single-session mission objective with live progress and a completion state.
- Time Attack uses the same 5,000-point target within its 60-second run and reports whether the target was reached when time expires.
- Coin rewards remain a separate local progression counter at one coin per 2,500 points; best drift score and coin balance persist in app preferences.
- Ghost lap, circuit checkpoints, full mission variety, and garage customization remain open items for Stage 3B/Stage 4.
- CI run #103 passed build, JNI export checks for arm64-v8a/armeabi-v7a, APK asset checks, and artifact upload. Device runtime testing remains outstanding.


## Stage 2D — City Kit scale and drift-park clearance

- [x] CI run #102 completed successfully for Stage 3A drive modes and local score progression.
- [x] CI run #103 completed successfully on the model-aligned collision commit; Android APK build, both ABI JNI exports, and staged-asset checks all passed.
- [x] Inspected the staged City Kit GLB bounds directly: road tiles are 1×1 units, roundabout tiles are 3×3, cones are approximately 0.075×0.094, and barriers approximately 0.135×0.26 before placement scale.
- [x] Increased cone/barrier/traffic-light placement scale to useful scene dimensions, moved buildings and trees away from the drift-parking footprint, and shifted the parking-bay markings into a clear area.
- [ ] In-game appearance, exact object placement, and handling still need physical-device validation.


## Stage 4B — persistent missions

- [x] Add three repeatable-to-track but one-time-to-complete career objectives: 5,000 drift points, combo x5, and 80 km/h.
- [x] Persist the completion mask and the one-time 5-coin mission reward in Android preferences.
- [x] Expose mission status from the main menu, pause screen, and in-game HUD without replacing drive modes or score rewards.
- [ ] CI for this mission UI/state update is pending.
- [ ] Circuit start/finish checkpoints, lap timer, and ghost replay remain outstanding; Time Attack is still a 60-second drift-score challenge.


## Stage 5A — garage customization and performance upgrades

- [x] Add a persistent garage panel from the main menu, pause menu, and in-game HUD.
- [x] Add factory, electric-blue, crimson, violet, gold, and pearl-white paint choices while preserving original GLB texture detail with a shader tint.
- [x] Add factory/silver/gold/cyan/gunmetal wheel tint styles using existing wheel model parts (no replacement rim models supplied).
- [x] Add off/cyan/pink/amber/green underglow using a 48-segment ground decal rendered by the existing mark shader.
- [x] Add three-level engine and grip upgrades that change physics acceleration/top speed and lateral grip.
- [x] Persist garage selections, unlocks, upgrade levels, and coin balance in local preferences; purchases spend earned coins.
- [ ] CI verification of this garage update is pending.
- [ ] Visual calibration of paint masks, wheel part tagging, underglow height, and upgrade balance remains device-testing work.
