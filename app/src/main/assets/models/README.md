# Player vehicle model

Selected starter model: Kenney Car Kit 3.1 — hatchback-sports.glb.

The matching file has been extracted from the Car Kit ZIP supplied in chat and is available as player_car.glb.

## Easiest upload from a phone

Upload the extracted player_car.glb file directly to this exact repository path on branch assets:

app/src/main/assets/models/player_car.glb

This is the runtime path read by C++. No manual ZIP extraction is needed on the phone.

Alternatively, upload the original ZIP to the repository root as:

kenney_car-kit.zip

The GitHub Actions workflow extracts only Models/GLB format/hatchback-sports.glb and stages it as player_car.glb for the APK build.

## Inspected model layout

The selected GLB contains separate mesh nodes:
- body
- wheel-front-left
- wheel-front-right
- wheel-back-left
- wheel-back-right

Coordinate convention: +Y up, +Z forward. The loader preserves each node's transform and mesh range. The GLB references an external Textures/colormap.png image; NeonDrift does not require that image in this stage. Mesh geometry remains usable and the loader logs that the texture is deferred.

## License

The supplied Car Kit 3.1 License.txt identifies the pack as Creative Commons Zero (CC0 1.0). Kenney / www.kenney.nl credit is appreciated but not required.

If the model is missing or parsing fails, the native game uses a generated low-poly primitive car instead. Missing assets do not block APK builds.
