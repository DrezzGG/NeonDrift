# Model assets

Upload the player vehicle as: player_car.glb

Full repository path:
app/src/main/assets/models/player_car.glb

Recommended source from the supplied Kenney Car Kit 3.1 archive:
Models/GLB format/hatchback-sports.glb

Rename that file to player_car.glb when uploading it here.

Runtime path read by C++:
models/player_car.glb

## Model layout inspected

The supplied GLB contains five mesh nodes:
- body
- wheel-front-left
- wheel-front-right
- wheel-back-left
- wheel-back-right

Coordinate convention: +Y is up and +Z is forward. The loader keeps each node's transform and mesh range separate so later renderer/vehicle code can steer the front wheels and rotate the wheels.

## Texture handling

The source GLB references an external image named Textures/colormap.png. NeonDrift currently does not require or load external image files. The loader therefore keeps the mesh geometry, logs that the optional texture is deferred, and the renderer will use procedural material colors until texture support is intentionally added.

A missing or invalid GLB produces a low-poly primitive fallback car and a Logcat warning. The asset is optional for APK build and startup.
