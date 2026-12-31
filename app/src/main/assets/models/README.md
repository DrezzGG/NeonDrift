# Player vehicle model

Selected starter model: Kenney Car Kit 3.1 — `hatchback-sports.glb`.

The model is already included in this repository as `player_car.glb.xz`. It is compressed losslessly to keep Git storage small. The build script expands it to:

`app/src/main/assets/models/player_car.glb`

No phone upload, manual extraction, or extra ZIP is required.

## Inspected model layout

The selected GLB contains separate mesh nodes:
- body
- wheel-front-left
- wheel-front-right
- wheel-back-left
- wheel-back-right

Coordinate convention: +Y up, +Z forward. The loader preserves each node's transform and mesh range. The GLB references an external `Textures/colormap.png` image; NeonDrift defers that texture at this stage while retaining usable mesh geometry.

## License

Kenney Car Kit 3.1 is CC0 1.0 Universal. The model content is not modified; XZ compression and decompression are lossless.
