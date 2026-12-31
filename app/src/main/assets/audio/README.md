# Audio assets — NeonDrift

The engine supports WAV, MP3 and OGG (Ogg Vorbis). Only audio with verified redistribution terms is staged into Android assets.

## Verified runtime mapping

| Repository source file | Runtime asset path | Role | License |
|---|---|---|---|
| loop_0.wav | audio/engine/loop_0.wav | Lowest RPM / idle engine layer | CC0 — domasx2, OpenGameArt |
| loop_1.wav | audio/engine/loop_1.wav | Low RPM | CC0 — domasx2, OpenGameArt |
| loop_2.wav | audio/engine/loop_2.wav | Medium RPM | CC0 — domasx2, OpenGameArt |
| loop_3.wav | audio/engine/loop_3.wav | High RPM | CC0 — domasx2, OpenGameArt |
| loop_4.wav | audio/engine/loop_4.wav | Very high RPM | CC0 — domasx2, OpenGameArt |
| loop_5.wav | audio/engine/loop_5.wav | Maximum RPM | CC0 — domasx2, OpenGameArt |

Source: https://opengameart.org/content/racing-car-engine-sound-loops (author: domasx2).

## Unverified audio — disabled

- `tires_squal_loop.wav`: source and redistribution license are still being checked.
- `sfx kart game.mp3`: source and redistribution license are still being checked; audible contents are also unverified.

Neither file is staged into Android assets or included in release APKs. The runtime tire-skid and unassigned-SFX paths default to empty strings, so those channels remain silent. Do not re-enable them until the license is verified and the credits are updated.

## Engine mapping and behavior

The native mixer linearly crossfades the six engine layers in array order from loop_0 at normalized vehicle speed 0.0 to loop_5 at 1.0. The bootstrap currently holds 0.0 until vehicle physics supplies real speed. Missing or invalid clips log a warning and remain silent.

## Build-time staging

The workflow calls `scripts/stage_assets.sh`. It copies the six verified CC0 engine loops into `app/src/main/assets/audio/engine` and removes any stale copies of unverified audio from the Android asset output. Original source files are not moved or deleted.

## Add the Kenney vehicle ZIP from a phone

Upload the ZIP to the repository root on branch assets with this exact name:

`kenney_car-kit.zip`

The workflow extracts only `Models/GLB format/hatchback-sports.glb` and places it at:

`app/src/main/assets/models/player_car.glb`

No need to extract the ZIP manually on Android. If the ZIP or model is missing, the game uses a generated primitive vehicle instead.
