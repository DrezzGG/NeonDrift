# Audio assets — NeonDrift

The engine supports WAV, MP3 and OGG (Ogg Vorbis). MP3 music is decoded progressively on background worker threads into bounded PCM ring buffers; the full decoded songs are never held in memory, and the Oboe realtime callback performs no file I/O or MP3 decoding.

## Verified audio

| Source file | Runtime asset path | Role | License |
|---|---|---|---|
| loop_0.wav through loop_5.wav | audio/engine/loop_0.wav … loop_5.wav | Six engine RPM layers | CC0 — domasx2, OpenGameArt |
| racing_game_menu_bpm165.mp3 | audio/music/racing_game_menu_bpm165.mp3 | Menu music, looping | CC0 — MintoDog, OpenGameArt |
| darkness_road_climax_remake_bpm180.mp3 | audio/music/darkness_road_climax_remake_bpm180.mp3 | Drift/gameplay music, looping | CC0 — MintoDog, OpenGameArt |
| mp3_racing_game_finish_jingle.zip | audio/race_events/start.mp3 | Start cue | CC0 — MintoDog, OpenGameArt |
| mp3_racing_game_finish_jingle.zip | audio/race_events/countdown.mp3 | Countdown cue | CC0 — MintoDog, OpenGameArt |
| mp3_racing_game_finish_jingle.zip | audio/race_events/final_lap.mp3 | Final-lap cue | CC0 — MintoDog, OpenGameArt |
| mp3_racing_game_finish_jingle.zip | audio/race_events/finish.mp3 | Finish cue | CC0 — MintoDog, OpenGameArt |

The staging script identifies race-event MP3s by their original filename keywords, records the selected source names in `audio/race_events/manifest.txt`, and uses the canonical runtime paths above. A cue with no matching source filename is left silent rather than assigned an unrelated clip.

## Runtime controls

- `AudioEngine::setMusicVolume(0.0f … 1.0f)` controls menu and drift music.
- `AudioEngine::setSfxVolume(0.0f … 1.0f)` controls engine, tire, one-shot, and race-event SFX.
- `AudioEngine::setMusicScene(AudioMusicScene::Menu)` starts menu music.
- `AudioEngine::setMusicScene(AudioMusicScene::Drift)` crossfades to drift music.
- `AudioEngine::playRaceCue(RaceAudioCue::Start)`, `Countdown`, `FinalLap`, and `Finish` trigger the related streamed one-shot MP3.

The current bootstrap screen is still the menu/boot state. The drift-scene and race-cue APIs are ready for calls from the gameplay/race-state code when those transitions are implemented.

## Unverified audio — disabled

- `tires_squal_loop.wav`: source and redistribution license are still being checked.
- `sfx kart game.mp3`: source and redistribution license are still being checked; audible contents are also unverified.

Neither file is staged into Android assets. The runtime paths remain empty and their channels stay silent.

## Engine mapping and fallback

The six CC0 engine loops crossfade in array order from loop_0 (lowest RPM) to loop_5 (maximum RPM). The bootstrap holds normalized speed at 0.0 until vehicle physics supplies a real value. Missing or invalid assets log a warning and leave the affected channel silent.

The Kenney vehicle model is optional. If it is missing, the runtime uses the generated primitive vehicle fallback.
