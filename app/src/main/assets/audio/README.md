# Audio assets — NeonDrift

The engine supports WAV, MP3 and OGG (Ogg Vorbis). Menu and drift MP3 music is decoded progressively on background worker threads into bounded PCM ring buffers. The complete songs are never decoded into memory, and the Oboe realtime callback performs no file I/O or MP3 decoding.

## Engine and music

| Source | Runtime path | Role | License |
|---|---|---|---|
| loop_0.wav … loop_5.wav | audio/engine/loop_0.wav … loop_5.wav | Six engine RPM layers | CC0 — domasx2 |
| racing_game_menu_bpm165.mp3 | audio/music/racing_game_menu_bpm165.mp3 | Menu music, looping | CC0 — MintoDog |
| darkness_road_climax_remake_bpm180.mp3 | audio/music/darkness_road_climax_remake_bpm180.mp3 | Drift/gameplay music, looping | CC0 — MintoDog |

## Skid and SFX bank

| Source | Runtime path | Role | License |
|---|---|---|---|
| “Car tire squeal skid loop”, audible-edge (Tom Haigh) | audio/sfx/tires_squal_loop.wav | Tire skid loop controlled by normalized skid amount | CC BY 3.0 |
| SuperTuxKart sound effects, Scribe | audio/sfxbank/sfx_kart_game.mp3 | Licensed source bank, retained whole for later event mapping | CC0 |

Required attribution for the tire loop: “Car tire squeal skid loop” by audible-edge (Tom Haigh), OpenGameArt.org, CC BY 3.0 — https://opengameart.org/content/car-tire-squeal-skid-loop. The WAV is used unchanged; it is not edited, cut, or converted.

The Scribe MP3 is packaged but not auto-played as a single one-shot because it is a collection of sound effects rather than one individual event. It is kept whole and unchanged.

## Race-event jingles

The checked-in ZIP by MintoDog is scanned by its actual archive filenames:

- Course Intro (Jingle) → audio/race_events/course_intro.mp3
- Start Grid (Jingle) → audio/race_events/start.mp3
- Final Lap (Jingle) → audio/race_events/final_lap.mp3
- Race Finish Best (Jingle) → audio/race_events/finish.mp3
- Race Finish Good (Jingle) → audio/race_events/finish_good.mp3
- Race Finish Bad (Jingle) → audio/race_events/finish_bad.mp3

There is no countdown-named MP3 in the ZIP, so the countdown path is deliberately empty and returns false. The selected members are extracted byte-for-byte without cutting or re-encoding.

## Runtime controls

- `AudioEngine::setMusicVolume(0.0f … 1.0f)` controls menu and drift music.
- `AudioEngine::setSfxVolume(0.0f … 1.0f)` controls engine, tire, one-shot, and race-event SFX.
- `AudioEngine::setMusicScene(AudioMusicScene::Menu)` starts menu music.
- `AudioEngine::setMusicScene(AudioMusicScene::Drift)` crossfades to drift music.
- `AudioEngine::playRaceCue(...)` exposes start, countdown, final-lap, finish, course-intro, finish-good, and finish-bad events.

The bootstrap screen still represents the menu/boot state. Drift-scene and race-event APIs are ready for calls from the gameplay state machine.

## Build-time staging

The original source files remain in the repository root as provenance copies and are copied into the Android asset tree by `scripts/stage_assets.sh`. The same source files are also checked into their runtime paths under `app/src/main/assets/audio/` for inspection and reliable packaging.

## Engine mapping and fallback

The six CC0 engine loops crossfade in array order from loop_0 (lowest RPM) to loop_5 (maximum RPM). The bootstrap holds normalized speed at 0.0 until vehicle physics supplies a real value. The tire loop stays quiet until drift physics supplies a nonzero skid amount. Missing or invalid assets log a warning and leave the affected channel silent.
