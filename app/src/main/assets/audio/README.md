# Audio assets — NeonDrift

The engine supports WAV, MP3 and OGG (Ogg Vorbis). MP3 music is decoded progressively on background worker threads into bounded PCM ring buffers; the full decoded songs are never held in memory, and the Oboe realtime callback performs no file I/O or MP3 decoding.

## Verified audio

| Source file | Runtime asset path | Role | License |
|---|---|---|---|
| loop_0.wav through loop_5.wav | audio/engine/loop_0.wav … loop_5.wav | Six engine RPM layers | CC0 — domasx2, OpenGameArt |
| racing_game_menu_bpm165.mp3 | audio/music/racing_game_menu_bpm165.mp3 | Menu music, looping | CC0 — MintoDog, OpenGameArt |
| darkness_road_climax_remake_bpm180.mp3 | audio/music/darkness_road_climax_remake_bpm180.mp3 | Drift/gameplay music, looping | CC0 — MintoDog, OpenGameArt |
| mp3_racing_game_finish_jingle.zip | audio/race_events/course_intro.mp3 | Course intro jingle | CC0 — MintoDog |
| mp3_racing_game_finish_jingle.zip | audio/race_events/start.mp3 | Start-grid jingle | CC0 — MintoDog |
| mp3_racing_game_finish_jingle.zip | audio/race_events/countdown.mp3 | Not present in archive; intentionally silent | — |
| mp3_racing_game_finish_jingle.zip | audio/race_events/final_lap.mp3 | Final-lap jingle | CC0 — MintoDog |
| mp3_racing_game_finish_jingle.zip | audio/race_events/finish.mp3 | Default finish: Race Finish Best | CC0 — MintoDog |
| mp3_racing_game_finish_jingle.zip | audio/race_events/finish_good.mp3 | Race Finish Good result | CC0 — MintoDog |
| mp3_racing_game_finish_jingle.zip | audio/race_events/finish_bad.mp3 | Race Finish Bad result | CC0 — MintoDog |

The staging script matches the exact archive names, records selected source filenames in `audio/race_events/manifest.txt`, and uses the canonical runtime paths above. The ZIP contains Course Intro, Start Grid, Final Lap, and Race Finish Bad/Good/Best, but no countdown MP3. Countdown is deliberately disabled rather than using an unrelated jingle.

## Runtime controls

- `AudioEngine::setMusicVolume(0.0f … 1.0f)` controls menu and drift music.
- `AudioEngine::setSfxVolume(0.0f … 1.0f)` controls engine, tire, one-shot, and race-event SFX.
- `AudioEngine::setMusicScene(AudioMusicScene::Menu)` starts menu music.
- `AudioEngine::setMusicScene(AudioMusicScene::Drift)` crossfades to drift music.
- `AudioEngine::playRaceCue(RaceAudioCue::Start)`, `FinalLap`, and `Finish` trigger the related streamed one-shot MP3.
- `CourseIntro`, `FinishGood`, and `FinishBad` are also exposed for the archive's other named variants. `Countdown` has no source clip in the ZIP and therefore returns false while staying silent.

The current bootstrap screen is still the menu/boot state. The drift-scene and race-cue APIs are ready for calls from the gameplay/race-state code when those transitions are implemented.

## Unverified audio — disabled

- `tires_squal_loop.wav`: source and redistribution license are still being checked.
- `sfx kart game.mp3`: source and redistribution license are still being checked; audible contents are also unverified.

Neither file is staged into Android assets. The runtime paths remain empty and their channels stay silent.

## Engine mapping and fallback

The six CC0 engine loops crossfade in array order from loop_0 (lowest RPM) to loop_5 (maximum RPM). The bootstrap holds normalized speed at 0.0 until vehicle physics supplies a real value. Missing or invalid assets log a warning and leave the affected channel silent.

The Kenney vehicle model is optional. If it is missing, the runtime uses the generated primitive vehicle fallback.
