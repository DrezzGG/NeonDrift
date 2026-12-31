# Audio assets

Upload Ogg Vorbis files with these exact names:

| Purpose | File name | Required |
|---|---|---|
| Engine idle loop | engine_idle.ogg | Optional |
| Engine acceleration loop | engine_drive.ogg | Optional |
| Tire skid loop | tire_screech.ogg | Optional |
| Collision one-shot | collision.ogg | Optional |
| UI confirmation one-shot | ui_confirm.ogg | Optional |
| Menu music | music_menu.ogg | Optional |

Full repository path for each file:
app/src/main/assets/audio/<file-name>

Runtime paths used by C++ omit the app/src/main/assets/ prefix, for example audio/engine_idle.ogg.

No audio file is required to build or launch the game. Missing or invalid files are logged and leave the corresponding clip silent. Use Ogg Vorbis encoding, not Ogg Opus.
