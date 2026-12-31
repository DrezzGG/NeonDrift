# Camera and physics pipeline

This revision keeps the current single-player white arena and moves camera and movement timing into explicit systems.

## Simulation timing

- Vehicle physics uses a fixed 60 Hz step (1/60 s), accumulated independently of render FPS.
- The loop allows up to 12 catch-up steps per rendered frame (0.20 s). A longer OS stall is clamped and stale backlog is discarded to avoid the spiral of death.
- Wheel spin, acceleration, yaw, drift response, skid-mark age, and CPU particle movement are updated from fixed-step delta time.
- Camera spring, roll, and FOV use render delta time and subdivide long frames into <=1/60 s integration steps.

## Camera rig tuning

The tuning constants live in the tuning namespace in main.cpp.

| Parameter | Default | Purpose |
|---|---:|---|
| kCameraHeight | 15.5 | Fixed world-Y height. Camera gestures cannot change it. |
| kCameraFollowDistance | 10.5 | World-space spring-arm trailing distance. |
| kCameraLookAhead | 5.0 | How far ahead the camera aims at low speed. |
| kCameraSpeedLookAhead | 3.0 | Additional forward look distance at high speed. |
| kCameraLagSeconds | 0.12 | Velocity-based lag to communicate acceleration. |
| kCameraSpringStrength | 30.0 | Higher values tighten follow response. |
| kCameraDampingRatio | 0.92 | Around 1.0 is critically damped; lower values add overshoot. |
| kCameraRollMaxRadians | 2.8 degrees | Maximum bank while turning. |
| kCameraBaseFov | 42 degrees | FOV while stationary. |
| kCameraSpeedFov | 6 degrees | Additional FOV at max vehicle speed. |

The Java camera gesture sends only X/Z world offsets. Camera Y remains locked. FOV is speed-driven because the current vehicle controller does not yet expose a separate boost input.

## Collision and recovery

- When the map is missing, the fallback practice arena uses rectangular bounds inset by the vehicle collision radius.
- A physics movement is divided into <=0.20 world-unit segments before collision checks, reducing tunneling at the current top speed.
- The player collision radius is 1.45 world units.
- The same circle-overlap path is ready for traffic actors. The current scene intentionally spawns no NPC cars, so the traffic list remains empty; no extra cars are added to the arena.
- The safe point is updated only well inside the perimeter. Repeated collisions while throttle is held and speed remains below 2.0 for 1.35 seconds trigger a 0.70-second smooth recovery to that point.

The arena currently has perimeter barriers, not a road network with individual guardrail segments or roadside props. The same sub-step collision function can be extended with segment and capsule colliders when those level objects are added.

## Depth ordering

Opaque meshes use a 24-bit depth attachment, GL_DEPTH_TEST, and GL_LEQUAL. EGL requests a 24-bit window depth buffer and falls back to 16-bit if required by the device. The off-screen render target also keeps a 24-bit depth attachment.

Opaque 3D cars, signs, and props should use the depth buffer, not painter sorting by world Z: camera-space depth is perspective-dependent and a fixed Y/Z sort would make correct 3D intersections worse. Transparent tire decals are explicitly sorted back-to-front by camera distance. Smoke particles remain depth-tested against opaque geometry and do not write to the depth buffer.

## Current scope and validation

The white arena has one player car, a flat floor, tire marks, and GPU smoke. There are no NPC cars, trees, or road signs in this scene yet, so those objects cannot be visually validated until they exist. Build CI validates both Android ABIs and the JNI export, but a real-device test is still required for camera feel, collision response, and GPU-driver compatibility.
 
## Map integration and collision limits

- low_poly_race_track.glb is loaded at startup and rendered as static textured GLB geometry.
- Player limits are derived from transformed X/Z bounds of the loaded map. Collision remains a conservative axis-aligned bounding rectangle, not per-triangle road or guardrail collision.
- Boundary contact deflects the car toward the interior and preserves 90% of speed. Perimeter contacts no longer trigger anti-stuck respawn.
- No dedicated guardrail collider mesh is supplied yet; exact road-edge and obstacle collision needs authored colliders.

## Shadow settings

- Low / Medium / High adjust tessellation and opacity of the soft contact/blob shadow under the player car. This is not a full shadow-map system for all track objects.

## Neon GSR 1.0 and Snapdragon SGSR switch

- Neon GSR 1.0 is a portable GLES 3.0 spatial reconstruction/sharpening pass used with reduced-resolution render targets. It does not require compute shaders or vendor extensions, so the shader route is intended for PowerVR GLES 3.x compatibility.
- PowerVR is detected from GL_RENDERER / GL_VENDOR and automatically uses 0.75 internal render scale plus portable GSR1. The Snapdragon SGSR preference is stored; without Qualcomm's official SDK/backend, enabling it selects portable GSR1 rather than official Qualcomm SGSR.
- The spatial scaler has no motion-vector or temporal-history pass. Driver-level and visual validation still require a real PowerVR device.


## Mobile controls, camera and map normalization

- Mobile control textures use a 64dp icon size inside 86dp hit targets. Button mode has separate directional arrows; analog mode provides a left steering stick, while gas, brake and drift stay on the right.
- Screen-left/right steering mapping is corrected at the Java input layer, and the selected control mode is stored in Android preferences.
- Camera follow is set farther behind and lower for the normalized course, with reduced velocity lag, extra damping and lower drag-to-pan sensitivity.
- Only the TRII9 course mesh of the Sketchfab GLB is used for map rendering and gameplay bounds. The two oversized imported plane meshes are excluded. The course is recentered and inverse-scaled using its imported node transform.
- The contact shadow follows vehicle yaw/drift and subtly changes length and offset with speed. It remains a lightweight dynamic contact shadow, not full scene-wide shadow mapping.
- Engine loop gain is increased from 0.17 to 0.30 before the existing soft limiter.


## Stage 1 — handling and drift feedback

- Replaced the scalar-only slide approximation with independent world-space vehicle velocity and body yaw. Longitudinal drive/reverse, lateral grip loss, and handbrake rear-grip reduction are evaluated in the fixed physics step.
- Reverse is now a distinct input: it first slows forward motion, then accelerates backwards. The BRAKE touch action is the drift/handbrake action.
- Body roll and drift camera roll are tied to slip rather than rotating the whole vehicle to face its velocity.
- Rear-wheel contact points are taken from selected GLB wheel nodes when available; skid marks link consecutive contact samples as continuous strips. Smoke uses the same rear-wheel emit points, and collision impacts add a small spark particle type.
- The picker now prevents its inner vehicle list from losing vertical swipe gestures to the modal panel's parent scroll view.
- Drift smoke, tire dust, and collision sparks use a 256-particle typed GLES path with a matching CPU fallback. Layered soft sprites add depth to the smoke plume without ray-marching; this remains a mobile-friendly approximation, not true volumetric rendering.


## Stage 2A — map asset pipeline

The root assetpack ZIP contains four nested Kenney City Kit packs. A small subset is staged into Android assets by scripts/stage_assets.sh, retaining original GLB data, each pack's shared GLB colormap, and the supplied license text. CI checks selected roads, buildings, props, textures, and the manifest in every APK. The complete source archive is not copied into the APK.


## Map selection and road-surface collision

- The main menu and gameplay HUD expose the saved map choice: Infinity Flat Sandbox, Race Map, or Infinity Procedural Generation Sandbox. Selection is persisted in app preferences and causes the native map scene and renderer resources to reload.
- Infinity Flat Sandbox keeps the practice ground centered under the car and removes meaningful outer world limits.
- Race Map loads the supplied `low_poly_race_track.glb`. Its two oversized decorative Plane nodes are excluded. The visible TRII9 course is normalized with its imported scale and transform, and the default car spawn is placed on a broad straight section.
- Race collision triangles are extracted from transformed, upward-facing track mesh faces. Every swept movement substep checks the center and four oriented corners of the car footprint against those triangles; the large imported AABB is not used as the drivable surface.
- Infinity Procedural Generation Sandbox currently composes a first low-poly district from selected City Kit assets staged from the four nested archives in `assetpack.zip`. Each kit's supplied colormap and license notice are preserved. The scene includes road tiles, commercial/industrial/suburban buildings, trees, traffic-light and street-light props, cones, barriers, and fencing.
- Static collision boxes protect city buildings and larger street props. The city block is bounded while the flat sandbox is not.
- No dedicated drift-parking asset exists in the supplied archive. A Roads Kit roundabout model is used as a temporary drift-practice pad.
- The city layout is an initial deterministic composition of kit pieces, not yet a fully seeded infinite-city generator. NPC traffic, dynamic cones/tires, and richer prop collision remain planned.

## Build and device validation

- The asset-pipeline baseline is green on CI run #95: both Android ABI APKs built, JNI exports were found, and all staged City Kit files passed the package checks.
- The combined map runtime and 256-particle smoke/dust/spark update require a new build gate after commit.
- A green CI run validates compilation and package contents only. It does not prove visual scale, road alignment, handling feel, prop collision accuracy, GPU memory use, or performance on a physical phone.


### Stage 2C build gate repair
- The first combined runtime build exposed duplicate raw-string closing delimiters around the GLES compute and particle fragment shader literals. The duplicate delimiters are removed without changing shader source or map/effects logic. CI run #97 failed at C++ compilation; rerun is required.


## Drive modes and local score progression

- Three drive modes are selectable from the main menu and in-game HUD: Free Roam, a 60-second Time Attack drift challenge, and endless Drift Score.
- Drift points reward sustained slip and lateral velocity, with a combo multiplier that increases during continuous drift and returns to x1 after the grace period.
- The HUD reports speed, score/combo, Time Attack remaining time, wallet coins, and personal best. Android app preferences persist the selected mode, best drift score, and coin balance.
- One virtual coin is awarded per 2,500 points earned during a run. This is a local prototype reward counter; no purchases, networking, or monetized currency are involved.
- Time Attack currently runs as a 60-second drift-score challenge. Circuit checkpoints, lap timer, and ghost replay are not yet implemented.


## Vehicle footprint and map collision

- The selected car's collision footprint is calculated from transformed GLB vertices and refreshed whenever the car changes. The same footprint is used for road-surface checks and city obstacle overlap tests.
- Race collision samples the footprint centre, four corners, and four edge midpoints against upward-facing triangles from the imported track surface. The start heading is validated so the selected car begins fully on the asphalt.
- City Kit obstacle boxes are generated from the placed model's geometry and transform. Road pieces are intentionally non-solid; buildings, trees, fences, street lights, cones, and barriers are solid.
- The procedural city includes connected 14-unit road tiles and marked drift-parking bays beside a roundabout; the Infinity Flat Sandbox remains open.


## Drive modes and mission target — 2026-12-31

- Free Roam remains untimed; Time Attack starts on the first drive input and runs for 60 seconds; Drift Score remains an endless combo-scoring mode.
- The Time Attack and Drift Score HUD both use a 5,000-point drift mission objective. The Time Attack result reports complete or missed when its timer expires.
- Score and combo are computed from vehicle speed, yaw slip, lateral velocity, and skid activity. Best score and wallet coins are saved locally by the Android UI.
- This is an initial scoring mission, not yet a checkpoint/lap system. Ghost replay and a variety of mission types remain future work.


## City Kit prop dimensions and drift parking

- The staged GLB accessors were inspected to choose placement scales. The road and crossroad tiles are normalized to 1×1 units; the roundabout tile is approximately 3×3. Small cone/barrier props therefore use substantially larger placement scales than the road tiles.
- Building/tree placements are separated from the marked parking bays. Prop collision boxes continue to be calculated from each scaled/rotated GLB mesh, so their collision follows the visible assets.


## Persistent drift missions

- The menu, pause screen, and in-game HUD expose three locally saved missions: earn 5,000 drift points in a run, reach combo x5, and reach 80 km/h.
- Mission completion bits persist in Android app preferences. Completing all three awards a one-time 5-coin bonus; normal score-earned coin progression remains separate.
- These tasks are score/handling challenges, not race checkpoints. Circuit start/finish timing and ghost-lap replay remain unimplemented.


## Garage customization and handling progression

- Body paint uses a tint mixed over the original vehicle texture using its luminance, preserving texture details rather than replacing the supplied texture.
- Wheel appearance is tinted on existing model parts identified by the GLB wheel nodes; no replacement wheel models were available in the supplied vehicle pack.
- Underglow is a low-cost 48-segment projected ellipse drawn on the ground with the existing mark shader. It is a visual decal, not scene lighting.
- Engine and grip upgrades are capped at level 3 and change acceleration/top speed and lateral grip respectively.
- Paint, wheel finish, underglow unlocks, upgrade levels, and coin purchases persist locally. Garage purchases require earned in-game coins.
