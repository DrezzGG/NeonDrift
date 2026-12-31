# NeonDrift — asset and third-party credits

This file records the source, license, and processing history for third-party assets included in the project.

## Game assets

| `low_poly_race_track.glb` | elhayel77, [Low poly race track](https://sketchfab.com/3d-models/low-poly-race-track-d672faf6f9674ca1833921dba1984a9c) | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) | Embedded GLB track mesh and PNG texture, loaded at runtime. Attribution required. |

| Asset | Source | License | Notes |
|---|---|---|---|
| `models/hatchback-sports.glb` and `models/Textures/colormap.png` | Kenney, Car Kit 3.1, `Models/GLB format/hatchback-sports.glb` and `Models/FBX format/Textures/colormap.png` | CC0 1.0 Universal | Extracted byte-for-byte from the root `kenney_car-kit.zip` during staging. The GLB is the runtime player vehicle; the shared Kenney colormap is staged separately for GLB URI lookup. |
| `ui/mobile_controls/` | Kenney, Mobile Controls (1.0), created/distributed by Kenney on 2025-08-09 | CC0 1.0 Universal | Archive files are extracted without edits into Android assets; the original `License.txt` is included. Optional credit: Kenney / www.kenney.nl. |
| `loop_0.wav` through `loop_5.wav` | domasx2, [Racing Car Engine Sound Loops](https://opengameart.org/content/racing-car-engine-sound-loops) | CC0 | Six engine RPM layers. Source files are copied without trimming or re-encoding. |
| `racing_game_menu_bpm165.mp3` | MintoDog, OpenGameArt.org | CC0 | Menu background music, streamed from MP3 at runtime. Copied unchanged. |
| `darkness_road_climax_remake_bpm180.mp3` | MintoDog, OpenGameArt.org | CC0 | Drift/gameplay background music, streamed from MP3 at runtime. Copied unchanged. |
| `mp3_racing_game_finish_jingle.zip` | MintoDog, OpenGameArt.org | CC0 | Contains Course Intro, Start Grid, Final Lap, and Race Finish Bad/Good/Best. The build extracts selected MP3 members byte-for-byte. There is no countdown-named MP3 in the archive. |
| `tires_squal_loop.wav` — “Car tire squeal skid loop” | audible-edge (Tom Haigh), [OpenGameArt asset page](https://opengameart.org/content/car-tire-squeal-skid-loop) | [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/) | Tire skid/squeal loop. Attribution: “Car tire squeal skid loop” by audible-edge (Tom Haigh), licensed under CC BY 3.0. Original WAV is used unchanged: no edits, cuts, or format conversion. |
| `sfx kart game.mp3` — SuperTuxKart sound effects | Scribe, [OpenGameArt asset page](https://opengameart.org/content/supertuxkart-sound-effects) | CC0 | Packaged as an SFX source bank at `audio/sfxbank/sfx_kart_game.mp3`. The original MP3 is kept whole and unchanged; it is not played as one long one-shot because it contains a collection of effects rather than one mapped gameplay event. |

### Required audible-edge attribution

“Car tire squeal skid loop” by audible-edge (Tom Haigh), OpenGameArt.org:
https://opengameart.org/content/car-tire-squeal-skid-loop

License: Creative Commons Attribution 3.0 (CC-BY 3.0):
https://creativecommons.org/licenses/by/3.0/

The original `tires_squal_loop.wav` is used unchanged: no trimming, edits, or format conversion.

### Audio processing / modification log

| Asset | Processing performed | Changes to the source |
|---|---|---|
| `tires_squal_loop.wav` | Copied into Android assets and decoded at runtime as a WAV loop | None. Not trimmed, edited, or converted. |
| `sfx kart game.mp3` | Copied into Android assets as an SFX source bank | None. Not trimmed, edited, or converted. |
| Menu and drift MP3s | Copied and streamed by the incremental MP3 decoder | None. No re-encoding or whole-track PCM predecode. |
| Race jingle ZIP members | Selected named tracks extracted by the staging script | Extracted byte-for-byte; no trimming or re-encoding. |
| Engine WAV loops | Copied into the engine-layer asset directory | None. |
| Kenney hatchback-sports GLB and `Textures/colormap.png` | Extracted from `kenney_car-kit.zip` by the build staging script | Both archive members are extracted unchanged; no model or texture conversion. |

## Third-party code and runtime dependencies

| Component | Pinned version / revision | Source | License |
|---|---|---|---|
| cgltf | v1.15, commit 360db1a95480fe102ae9c69b27c5d101167ff5ba | https://github.com/jkuhlmann/cgltf | MIT |
| stb_image | v2.34 | https://github.com/nothings/stb | Public Domain or MIT; this project uses the Public Domain option |
| stb_vorbis | v1.25, commit 033efa1bcb750136ac98e997d53833b758e0089b | https://github.com/nothings/stb | MIT or Public Domain; this project uses the Public Domain option |
| dr_mp3 | v0.7.5, commit 113db5ac2a9c63eaef3da104b42356fba636ff66 | https://github.com/mackron/dr_libs | Public Domain or MIT-0; this project uses Public Domain |
| Oboe | 1.11.2 | https://github.com/google/oboe | Apache License 2.0 |
| AndroidX Games Activity | 4.4.2 | https://github.com/androidx/androidx | Apache License 2.0 |
| AndroidX Core | 1.19.0 | https://github.com/androidx/androidx | Apache License 2.0 |
| AndroidX AppCompat | 1.6.1 | https://github.com/androidx/androidx | Apache License 2.0 |

## Asset staging

- The checked-in Android asset tree contains the six CC0 engine loops, the two MintoDog music tracks, the audible-edge tire loop, and the Scribe SuperTuxKart SFX MP3 bank.
- `kenney_car-kit.zip` is staged to `models/hatchback-sports.glb` and `models/Textures/colormap.png`; the staging script checks both files before the Android build.
- `mobile-controls-1.0.zip` is extracted into `ui/mobile_controls/` and its member list is written to `ui/mobile_controls_manifest.txt`. See the archive's included license/readme files for its exact attribution terms.
- `scripts/stage_assets.sh` extracts the named MintoDog race-event jingles from the checked-in ZIP.
- The countdown cue remains silent because the archive does not contain a countdown-named MP3; no unrelated track is substituted.
- `player_car.glb.xz` is decompressed to `app/src/main/assets/models/player_car.glb` before the Android build. This does not require a manual upload or extraction step.
- If a required asset is absent or invalid, its channel remains silent or the primitive vehicle fallback is used; missing optional assets do not fail the build.

Keep this file with the project when redistributing it.
