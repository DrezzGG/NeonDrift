# NeonDrift — asset and third-party credits

This file records the source and license information currently known. Assets with unverified origin or redistribution terms are excluded from release APK builds until verified.

## Game assets

| Asset | Source | License | Notes |
|---|---|---|---|
| app/src/main/assets/models/player_car.glb | Kenney, Car Kit 3.1, Models/GLB format/hatchback-sports.glb | CC0 1.0 Universal | The supplied ZIP's License.txt states CC0 1.0. Credit to Kenney / www.kenney.nl is appreciated but not required. |
| loop_0.wav through loop_5.wav | domasx2, [Racing Car Engine Sound Loops](https://opengameart.org/content/racing-car-engine-sound-loops) | CC0 | Six engine RPM layers. Source and author are recorded for provenance. |
| racing_game_menu_bpm165.mp3 | MintoDog, OpenGameArt.org | CC0 | Menu background music; streamed from MP3 at runtime. Original file is kept at repository root and staged to audio/music. |
| darkness_road_climax_remake_bpm180.mp3 | MintoDog, OpenGameArt.org | CC0 | Drift/gameplay background music; streamed from MP3 at runtime. Original file is kept at repository root and staged to audio/music. |
| mp3_racing_game_finish_jingle.zip | MintoDog, OpenGameArt.org | CC0 | Contains Course Intro, Start Grid, Final Lap, and Race Finish Bad/Good/Best jingles. Staging maps these exact named files to separate streamed race cues. No countdown-named MP3 is present, so countdown remains silent. |
| tires_squal_loop.wav | Source being checked by project owner | **UNVERIFIED** | Not staged into Android assets or included in APKs. Runtime channel stays silent until the source and redistribution license are confirmed. |
| sfx kart game.mp3 | Source being checked by project owner | **UNVERIFIED** | Not staged into Android assets or included in APKs. Audible contents and redistribution license are not verified. |

### Audio release policy

- The six engine loops by domasx2 and the MintoDog music/jingle assets above are recorded as CC0 based on the project owner's source information.
- `tires_squal_loop.wav` and `sfx kart game.mp3` remain **UNVERIFIED** and must not be included in APKs until their sources and redistribution permissions are confirmed.
- Menu/drift music is decoded incrementally on a background worker into a bounded PCM ring buffer. The complete decoded tracks are never stored in memory.
- Music and SFX have separate runtime volume controls. The race-event API exposes start, countdown, final-lap, and finish cues to the gameplay state machine.
- The staging script removes stale copies of unverified audio before packaging.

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

- `scripts/stage_assets.sh` copies verified CC0 engine loops and music into Android assets.
- The MintoDog ZIP is scanned for its actual named tracks: Course Intro, Start Grid, Final Lap, and Race Finish Bad/Good/Best. These are staged under canonical cue names in `audio/race_events/`.
- No countdown-named MP3 exists in the archive, so `race_countdown` is intentionally an empty path and uses silent fallback.
- Unverified tire and kart SFX files are explicitly removed from Android asset output.
- If a race-event name cannot be matched, that cue stays silent; the rest of the build continues.
- If the Kenney model is absent or invalid, the C++ loader creates a primitive fallback vehicle.

Keep this file with the project when redistributing it.
