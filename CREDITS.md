# NeonDrift — asset and third-party credits

This file records the source and license information currently known. User-supplied audio is marked **TBD** until its original source and redistribution terms are confirmed.

## Game assets

| Asset | Source | License | Notes |
|---|---|---|---|
| app/src/main/assets/models/player_car.glb | Kenney, Car Kit 3.1, Models/GLB format/hatchback-sports.glb | CC0 1.0 Universal | The supplied ZIP's License.txt states CC0 1.0. Credit to Kenney / www.kenney.nl is appreciated but not required. The selected GLB has been extracted from the chat attachment; it can be uploaded directly to this path. Alternatively, the build workflow can extract it from kenney_car-kit.zip at the repository root on branch assets. |
| audio/engine/loop_0.wav through loop_5.wav | Uploaded by project owner to branch assets | **TBD — original source/license not provided** | Mono PCM WAV, 16-bit, 44.1 kHz. Used as six configurable engine RPM layers. |
| audio/sfx/tires_squal_loop.wav | Uploaded by project owner to branch assets | **TBD — original source/license not provided** | Mono PCM WAV, 24-bit, 96 kHz. Used as tire skid/squeal loop. |
| audio/unclassified/sfx_kart_game.mp3 | Uploaded by project owner to branch assets | **TBD — original source/license not provided** | MPEG-1 Layer III, 44.1 kHz, 192 kbps, approximately 81.9 seconds. ID3 encoder tag reports GarageBand 5.1C. Audible contents were not verified; it is packaged but not auto-played. |

### User-provided audio license check

The audio files are preserved and included in the development build. Before distributing NeonDrift, the project owner must confirm that these files were created by them or that their source licenses permit redistribution in a game.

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

- Original user audio files remain at the repository root and are copied into Android assets by scripts/stage_assets.sh during GitHub Actions builds.
- The Kenney ZIP is not required to be manually extracted on a phone. Upload it as kenney_car-kit.zip to the root of branch assets; the workflow extracts only hatchback-sports.glb.
- If the model is absent or invalid, the C++ loader creates a primitive fallback vehicle.
- If an audio file is absent or invalid, the affected channel stays silent and a warning is written to Logcat.

Keep this file with the project when redistributing it.
