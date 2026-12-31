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

- The perimeter boundary is a circle-radius-vs-arena-boundary check.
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