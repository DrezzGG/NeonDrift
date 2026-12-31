# Audio assets — NeonDrift

The engine accepts WAV, MP3 and OGG (Ogg Vorbis). Audio is staged into the APK by the build workflow; the original uploaded files stay at the repository root.

## Existing files and runtime mapping

| Repository source file | Runtime asset path | Role |
|---|---|---|
| loop_0.wav | audio/engine/loop_0.wav | Lowest RPM / idle engine layer |
| loop_1.wav | audio/engine/loop_1.wav | Low RPM |
| loop_2.wav | audio/engine/loop_2.wav | Medium RPM |
| loop_3.wav | audio/engine/loop_3.wav | High RPM |
| loop_4.wav | audio/engine/loop_4.wav | Very high RPM |
| loop_5.wav | audio/engine/loop_5.wav | Maximum RPM |
| tires_squal_loop.wav | audio/sfx/tires_squal_loop.wav | Looping tire squeal / skid |
| sfx kart game.mp3 | audio/unclassified/sfx_kart_game.mp3 | Packaged but intentionally not auto-played until its contents are identified |

## What was inspected

- loop_0–loop_5 are mono PCM WAV, 16-bit, 44.1 kHz, approximately 0.62–0.86 seconds each.
- Their measured zero-crossing rates rise in order from loop_0 to loop_5. This supports the relative low-to-high RPM mapping, but it is not a substitute for listening.
- tires_squal_loop.wav is mono PCM WAV, 24-bit, 96 kHz, 3 seconds.
- sfx kart game.mp3 is MPEG-1 Layer III, 44.1 kHz, 192 kbps, approximately 81.9 seconds. Its ID3 tag identifies GarageBand 5.1C as the encoder. Its audible contents could not be verified here, so it remains unassigned.

Edit audio_map.json to change the live file-to-role mapping. The native mixer linearly crossfades the six engine layers in array order from loop_0 at normalized vehicle speed 0.0 to loop_5 at 1.0; the bootstrap currently holds 0.0 until vehicle physics supplies real speed. The tire loop is controlled by normalized skid amount and stays silent until drift physics drives that value. Missing or invalid clips log a warning and remain silent.

## Build-time staging

The workflow calls scripts/stage_assets.sh. It copies the originals into app/src/main/assets/audio without modifying or deleting the originals.

## Add the Kenney vehicle ZIP from a phone

Upload the ZIP to the repository root on branch assets with this exact name:

kenney_car-kit.zip

The workflow extracts only Models/GLB format/hatchback-sports.glb and places it at:

app/src/main/assets/models/player_car.glb

No need to extract the ZIP manually on Android. If the ZIP or model is missing, the game uses a generated primitive vehicle instead.
