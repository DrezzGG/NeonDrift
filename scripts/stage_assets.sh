#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ANDROID_ASSETS="$ROOT/app/src/main/assets"
AUDIO_DIR="$ANDROID_ASSETS/audio"
MODEL_DIR="$ANDROID_ASSETS/models"

mkdir -p "$AUDIO_DIR/engine" "$AUDIO_DIR/sfx" "$AUDIO_DIR/unclassified" "$MODEL_DIR"

copy_optional() {
    local source="$1"
    local destination="$2"
    if [[ -f "$ROOT/$source" ]]; then
        mkdir -p "$(dirname "$destination")"
        cp "$ROOT/$source" "$destination"
        echo "Staged verified audio: $source -> $destination"
    else
        echo "::warning::Optional verified audio file not found: $source (runtime remains silent for this slot)"
    fi
}

# Remove unverified files that may have been copied by older versions of this
# script. They must not leak into release APKs from stale asset directories.
rm -f "$AUDIO_DIR/sfx/tires_squal_loop.wav" "$AUDIO_DIR/unclassified/sfx_kart_game.mp3"

# Only the six CC0 engine loops have verified redistribution terms.
for index in 0 1 2 3 4 5; do
    copy_optional "loop_${index}.wav" "$AUDIO_DIR/engine/loop_${index}.wav"
done

# Prefer an explicitly supplied model. Otherwise extract only the selected
# hatchback model from the Kenney Car Kit archive, if it has been uploaded.
PLAYER_MODEL="$MODEL_DIR/player_car.glb"
if [[ -s "$PLAYER_MODEL" ]]; then
    echo "Using existing model: $PLAYER_MODEL"
elif [[ -f "$ROOT/kenney_car-kit.zip" ]]; then
    TEMP_DIR="$(mktemp -d)"
    trap 'rm -rf "$TEMP_DIR"' EXIT
    unzip -q "$ROOT/kenney_car-kit.zip" -d "$TEMP_DIR"
    MODEL_SOURCE="$(find "$TEMP_DIR" -type f -path '*/Models/GLB format/hatchback-sports.glb' -print -quit)"
    if [[ -n "$MODEL_SOURCE" ]]; then
        cp "$MODEL_SOURCE" "$PLAYER_MODEL"
        echo "Extracted hatchback-sports.glb -> $PLAYER_MODEL"
    else
        echo "::warning::hatchback-sports.glb not found in Kenney ZIP; primitive vehicle fallback will be used"
    fi
else
    echo "::warning::kenney_car-kit.zip not found at repository root; primitive vehicle fallback will be used"
fi

echo "Asset staging complete. Unverified audio is excluded; missing optional assets do not fail the build."
