# NeonDrift — project continuation notes

Last updated: 2026-12-31
Working branch: `audio`

## Current scope

This branch is moving from the asset/audio staging foundation to a small playable mobile drift prototype.

## Asset pipeline status

- Root archive `kenney_car-kit.zip` contains `Models/GLB format/hatchback-sports.glb`.
- The GLB references `Textures/colormap.png`; the archive contains the colormap under `Models/FBX format/Textures/colormap.png`.
- `scripts/stage_assets.sh` extracts both files byte-for-byte to:
  - `app/src/main/assets/models/hatchback-sports.glb`
  - `app/src/main/assets/models/Textures/colormap.png`
- The script validates GLB and PNG signatures and logs the model image URI and UV attributes.
- Root archive `mobile-controls-1.0.zip` is extracted into `app/src/main/assets/ui/mobile_controls/`; its 1,435-file manifest is at `ui/mobile_controls_manifest.txt`. Its included `License.txt` identifies Kenney Mobile Controls 1.0 as CC0.
- The GLB loader now stores UV0 values and decodes PNG image bytes via stb_image v2.34. OpenGL texture upload and visible model rendering are implemented in the native loop.
- Mobile controls are layered as Android touch buttons over GameActivity and use native input state.

## Touch input and vehicle model

- Five touch actions: steer left, steer right, throttle, brake, and handbrake/drift.
- Native physics currently uses forward acceleration, rolling drag, braking, speed-limited bicycle-style yaw, a handbrake yaw boost, drift-angle smoothing, and lateral slip movement.
- Tire squeal is driven by the calculated skid amount; engine layers follow normalized speed; drift music crossfades in when the skid threshold is reached.
- Treat this as a prototype handling model, not a tuned or validated simulation. Test steering response, reverse/brake semantics, wheel rotation, model orientation/scale, and texture UV alignment on a device.

## Audio and attribution

- `tires_squal_loop.wav`: “Car tire squeal skid loop” by audible-edge (Tom Haigh), OpenGameArt, CC-BY 3.0. Original audio remains unchanged.
- `sfx kart game.mp3`: uploaded by Scribe, believed to be the SuperTuxKart effects pack and credited CC0 per its OpenGameArt page. Packaged as an unmodified source bank, not auto-played as a single effect. Do not activate individual sounds until their boundaries/content have been identified.
- Kenney Car Kit and Kenney Mobile Controls: CC0 1.0.
- MintoDog and domasx2 audio sources remain copied/extracted without audio edits.

## Build verification and known caveats

- Prior baseline CI for SHA `5373b233` succeeded for both `arm64-v8a` and `armeabi-v7a`.
- Diagnostic CI exposed two staging-script issues, both corrected. The cleaned staging step now completes and identifies the Kenney GLB/colormap plus the Kenney mobile controls archive.
- Native/Java compilation completed successfully on the earlier diagnostic run for both `arm64-v8a` and `armeabi-v7a`; its APK asset verification step was too brittle and has been replaced by a ZIP-based check for every APK.
- The current acceptance gate is the rerun on the latest branch head. It must prove the GLB, colormap PNG, and mobile-controls manifest are inside each APK.
- CI build success proves compilation/package checks only. It does not replace physical-device checks for touch layout, texture orientation, frame pacing, audio, or handling.
- The SFX collection remains non-autoplay by design. Race countdown remains silent because there is no countdown-named source cue in the jingle archive.

## Next continuation steps

1. Inspect the extracted mobile-controls image manifest and select the correct Kenney button art for each action. The UI has filename-hint lookup with a readable drawn fallback if a matching named image is absent.
2. Build and fix C++/Java compiler issues, then inspect APK entries and native startup logs.
3. Validate PNG/UV mapping, model facing/scale, and touch layout on an Android device.
4. Tune handling with acceleration/braking curves, grip, counter-steer, drift transition, and skid-audio threshold.
5. Only map Scribe SFX events after listening/identifying the source bank clips; never play the full MP3 as an effect.
