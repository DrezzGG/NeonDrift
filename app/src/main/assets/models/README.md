# Player vehicle model

Selected starter model: Kenney Car Kit 3.1 — hatchback-sports.glb.

Expected runtime path:
app/src/main/assets/models/player_car.glb

## Upload from a phone

1. Open the NeonDrift repository and switch to branch assets.
2. Upload the original Kenney Car Kit ZIP to the repository root.
3. Rename the ZIP exactly to kenney_car-kit.zip.
4. Commit the ZIP. GitHub Actions will extract only Models/GLB format/hatchback-sports.glb and stage it as player_car.glb inside the APK build.

The ZIP is not manually extracted or modified in the repository. The source archive's License.txt identifies Car Kit 3.1 as CC0 1.0.

## Inspected model layout

The selected GLB contains separate mesh nodes:
- body
- wheel-front-left
- wheel-front-right
- wheel-back-left
- wheel-back-right

Coordinate convention: +Y up, +Z forward. The loader preserves each node's transform and mesh range. The GLB references an external Textures/colormap.png image; NeonDrift does not require that image in this stage. Mesh geometry remains usable and the loader logs that the texture is deferred.

If the ZIP/model is not in the repository, or parsing fails, the native game uses a generated low-poly primitive car instead. Missing assets do not block APK builds.
