# NeonDrift — asset and third-party credits

This file records the source and license information currently known. Assets with unverified origin or redistribution terms are excluded from release APK builds until verified.

## Game assets

| Asset | Source | License | Notes |
|---|---|---|---|
| app/src/main/assets/models/player_car.glb | Kenney, Car Kit 3.1, Models/GLB format/hatchback-sports.glb | CC0 1.0 Universal | The supplied ZIP's License.txt states CC0 1.0. Credit to Kenney / www.kenney.nl is appreciated but not required. The selected GLB can be uploaded directly to this path or extracted from kenney_car-kit.zip at the repository root on branch assets. |
| loop_0.wav through loop_5.wav | domasx2, [Racing Car Engine Sound Loops](https://opengameart.org/content/racing-car-engine-sound-loops) | CC0 | Six engine RPM layers. Attribution is not required by CC0; source and author are recorded here for provenance. |
| tires_squal_loop.wav | Source being checked by project owner | **UNVERIFIED** | Not staged into Android assets or included in release APKs. Keep the runtime channel on its silent fallback until the source and redistribution license are confirmed. |
| sfx kart game.mp3 | Source being checked by project owner | **UNVERIFIED** | Not staged into Android assets or included in release APKs. Audible contents and redistribution license are not verified. |

### Audio release policy

- Only the six engine loops from domasx2 / OpenGameArt (CC0) are currently cleared for packaging.
- `tires_squal_loop.wav` and `sfx kart game.mp3` remain **UNVERIFIED** and must not be included in release APKs until their sources and redistribution permissions are confirmed.
- Runtime defaults for unverified channels are empty paths, so those channels remain silent. The engine layers continue to work.
- Original files may remain in the repository for review, but the staging script explicitly removes any stale copies from Android asset output before packaging.

## Third-party code and runtime dependencies

| Component | Pinned version / revision | Source | License |
|---|---|---|---|
| cgltf | v1.15, commit 360db1a95480fe102ae9c69b27c5d101167ff5ba | https://github.com/jkuhlmann/cgltf | MIT |
| stb_vorbis | v1.25, commit 033efa1bcb750136ac98e997d53833b758e0089b | https://github.com/nothings/stb | MIT or Public Domain; this project uses the Public Domain option |
| dr_mp3 | v0.7.5, commit 113db5ac2a9c63eaef3da104b42356fba636ff66 | https://github.com/mackron/dr_libs | Public Domain or MIT-0; this project uses Public Domain |
| Oboe | 1.11.2 | https://github.com/google/oboe | Apache License 2.0 |
| AndroidX Games Activity | 4.4.2 | https://github.com/androidx/androidx | Apache License 2.0 |
| AndroidX Core | 1.19.0 | https://github.com/androidx/androidx | Apache License 2.0 |
| AndroidX AppCompat | 1.6.1 | https://github.com/androidx/androidx | Apache License 2.0 |

## Asset staging

- `scripts/stage_assets.sh` copies only the six verified CC0 engine loops into Android assets.
- Unverified tire and MP3 files are explicitly removed from the Android asset output, including stale copies from earlier builds.
- The Kenney ZIP is not required to be manually extracted on a phone. Upload it as `kenney_car-kit.zip` to the root of branch `assets`; the workflow extracts only `hatchback-sports.glb`.
- If the model is absent or invalid, the C++ loader creates a primitive fallback vehicle.
- If an audio file is absent or invalid, the affected channel stays silent and a warning is written to Logcat.

Keep this file with the project when redistributing it.
