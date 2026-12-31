#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ANDROID_ASSETS="$ROOT/app/src/main/assets"
AUDIO_DIR="$ANDROID_ASSETS/audio"
MODEL_DIR="$ANDROID_ASSETS/models"

mkdir -p "$AUDIO_DIR/engine" "$AUDIO_DIR/sfx" "$AUDIO_DIR/unclassified" \
         "$AUDIO_DIR/music" "$AUDIO_DIR/race_events" "$MODEL_DIR"

copy_optional() {
    local source="$1"
    local destination="$2"
    if [[ -f "$ROOT/$source" ]]; then
        mkdir -p "$(dirname "$destination")"
        cp "$ROOT/$source" "$destination"
        echo "Staged verified asset: $source -> $destination"
    elif [[ -f "$AUDIO_DIR/$source" ]]; then
        echo "Using already-staged asset: $AUDIO_DIR/$source"
    else
        echo "::warning::Optional verified asset not found: $source (runtime remains silent for this slot)"
    fi
}

# Delete old unverified assets even if an earlier build left stale copies.
rm -f "$AUDIO_DIR/sfx/tires_squal_loop.wav" \
      "$AUDIO_DIR/unclassified/sfx_kart_game.mp3"

# CC0 engine loops by domasx2.
for index in 0 1 2 3 4 5; do
    copy_optional "loop_${index}.wav" "$AUDIO_DIR/engine/loop_${index}.wav"
done

# CC0 music by MintoDog; source files are currently at repository root.
copy_optional "racing_game_menu_bpm165.mp3" \
    "$AUDIO_DIR/music/racing_game_menu_bpm165.mp3"
copy_optional "darkness_road_climax_remake_bpm180.mp3" \
    "$AUDIO_DIR/music/darkness_road_climax_remake_bpm180.mp3"

# Extract the named race-event cues needed by the game. Keep the original ZIP
# untouched and use filename keywords rather than guessing from audio content.
RACE_ZIP="$ROOT/mp3_racing_game_finish_jingle.zip"
RACE_MANIFEST="$AUDIO_DIR/race_events/manifest.txt"
: > "$RACE_MANIFEST"
if [[ -f "$RACE_ZIP" ]]; then
    ZIP_ENTRIES="$(unzip -Z1 "$RACE_ZIP")"
    declare -a USED_ENTRIES=()

    choose_entry() {
        local pattern="$1"
        local entry base lower used
        while IFS= read -r entry; do
            [[ "${entry,,}" == *.mp3 ]] || continue
            [[ "$entry" != /* && "/$entry/" != *"/../"* ]] || continue
            base="${entry##*/}"
            lower="${base,,}"
            used=0
            for item in "${USED_ENTRIES[@]}"; do
                [[ "$item" == "$entry" ]] && used=1
            done
            [[ "$used" -eq 0 ]] || continue
            if [[ "$lower" =~ $pattern ]]; then
                printf '%s' "$entry"
                return 0
            fi
        done <<< "$ZIP_ENTRIES"
        return 1
    }

    stage_race_cue() {
        local cue="$1"
        local pattern="$2"
        local entry="$AUDIO_DIR/race_events/$cue.mp3"
        local selected
        selected="$(choose_entry "$pattern" || true)"
        if [[ -n "$selected" ]]; then
            unzip -p "$RACE_ZIP" "$selected" > "$entry"
            USED_ENTRIES+=("$selected")
            printf '%s <- %s\n' "$cue" "$selected" | tee -a "$RACE_MANIFEST"
            echo "Staged race cue: $selected -> $entry"
        else
            rm -f "$entry"
            printf '%s <- NOT FOUND (silent fallback)\n' "$cue" | tee -a "$RACE_MANIFEST"
            echo "::warning::No MP3 filename matched race cue '$cue'; cue remains silent"
        fi
    }

    stage_race_cue "course_intro" "course.intro"
    stage_race_cue "start" "start.grid"
    stage_race_cue "countdown" "countdown"
    stage_race_cue "final_lap" "final.lap"
    stage_race_cue "finish" "race.finish.best"
    stage_race_cue "finish_good" "race.finish.good"
    stage_race_cue "finish_bad" "race.finish.bad"
else
    echo "::warning::Race jingle ZIP not found; race-event cues remain silent"
    printf 'Race event archive missing; all cues silent.\n' > "$RACE_MANIFEST"
fi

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

echo "Asset staging complete. MP3 music streams from disk-backed assets; unverified audio stays excluded."
