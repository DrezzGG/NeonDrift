# NeonDrift — Asset and third-party credits

This file records known sources and licenses. Entries marked TBD must be completed with the original source and license before distributing the game.

## Game assets

| Asset / runtime path | Source | License | Notes |
|---|---|---|---|
| app/src/main/assets/models/player_car.glb | Kenney, Car Kit 3.1, source file Models/GLB format/hatchback-sports.glb from the archive supplied for NeonDrift | CC0 1.0 Universal | The supplied archive's License.txt identifies the pack as CC0. Credit to Kenney / www.kenney.nl is appreciated but not required. The model is not yet committed; upload it at the exact path above. |
| audio/engine_idle.ogg | User-supplied audio | TBD — source/license not supplied yet | Optional runtime slot; not present yet. |
| audio/engine_drive.ogg | User-supplied audio | TBD — source/license not supplied yet | Optional runtime slot; not present yet. |
| audio/tire_screech.ogg | User-supplied audio | TBD — source/license not supplied yet | Optional runtime slot; not present yet. |
| audio/collision.ogg | User-supplied audio | TBD — source/license not supplied yet | Optional runtime slot; not present yet. |
| audio/ui_confirm.ogg | User-supplied audio | TBD — source/license not supplied yet | Optional runtime slot; not present yet. |
| audio/music_menu.ogg | User-supplied audio | TBD — source/license not supplied yet | Optional runtime slot; not present yet. |

### Audio files already found on branch audio

These files are currently stored at the repository root, and their extensions are WAV/MP3 rather than OGG. Their content has not been identified by listening, and their original source/license was not included with the files. They are not loaded by the new runtime asset paths yet.

| Current repository file | Source | License |
|---|---|---|
| loop_0.wav through loop_5.wav | Uploaded to repository by project owner | TBD — please record original source and license |
| tires_squal_loop.wav | Uploaded to repository by project owner | TBD — please record original source and license |
| sfx kart game.mp3 | Uploaded to repository by project owner | TBD — please record original source and license |

## Third-party code

| Component | Pinned version / revision | Source | License |
|---|---|---|---|
| cgltf | v1.15, commit 360db1a95480fe102ae9c69b27c5d101167ff5ba | https://github.com/jkuhlmann/cgltf | MIT License. The copyright and license notice are retained in app/src/main/cpp/third_party/cgltf.h. |
| stb_vorbis | v1.25, commit 033efa1bcb750136ac98e997d53833b758e0089b | https://github.com/nothings/stb | Dual-licensed under MIT or Public Domain (Unlicense); this project relies on the Public Domain option. The license notice is retained in app/src/main/cpp/third_party/stb_vorbis.c. |


### Runtime dependencies

| Component | Pinned version | Source | License |
|---|---|---|---|
| AndroidX AppCompat | 1.6.1 | https://github.com/androidx/androidx | Apache License 2.0 |
| AndroidX Core | 1.19.0 | https://github.com/androidx/androidx | Apache License 2.0 |
| AndroidX Games Activity | 4.4.2 | https://developer.android.com/games/agdk/game-activity and https://github.com/androidx/androidx | Apache License 2.0 |
| Oboe | 1.11.2 | https://github.com/google/oboe | Apache License 2.0 |

## License checklist

- Keep this file in the repository when redistributing NeonDrift.
- Add the original source and license for each user-provided OGG before release.
- If you replace player_car.glb with a different model, update the model source and license row above.
