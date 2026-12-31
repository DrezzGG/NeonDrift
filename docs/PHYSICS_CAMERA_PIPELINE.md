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
