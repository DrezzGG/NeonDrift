#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ANDROID_ASSETS="$ROOT/app/src/main/assets"
AUDIO_DIR="$ANDROID_ASSETS/audio"
MODEL_DIR="$ANDROID_ASSETS/models"

mkdir -p "$AUDIO_DIR/engine" "$AUDIO_DIR/sfx" "$AUDIO_DIR/sfxbank" \
         "$AUDIO_DIR/unclassified" "$AUDIO_DIR/music" "$AUDIO_DIR/race_events" \
         "$MODEL_DIR"

copy_optional() {
    local source="$1"
    local destination="$2"
    if [[ -f "$ROOT/$source" ]]; then
        mkdir -p "$(dirname "$destination")"
        cp "$ROOT/$source" "$destination"
        echo "Staged asset: $source -> $destination"
    elif [[ -f "$destination" ]]; then
        echo "Using checked-in Android asset: $destination"
    else
        echo "::warning::Optional asset not found: $source (runtime fallback remains active)"
    fi
}

# CC0 engine loops by domasx2.
for index in 0 1 2 3 4 5; do
    copy_optional "loop_${index}.wav" "$AUDIO_DIR/engine/loop_${index}.wav"
done

# CC BY 3.0 tire skid audio and CC0 SuperTuxKart SFX source bank.
copy_optional "tires_squal_loop.wav" "$AUDIO_DIR/sfx/tires_squal_loop.wav"
copy_optional "sfx kart game.mp3" "$AUDIO_DIR/sfxbank/sfx_kart_game.mp3"

# CC0 menu and drift tracks by MintoDog.
copy_optional "racing_game_menu_bpm165.mp3" \
    "$AUDIO_DIR/music/racing_game_menu_bpm165.mp3"
copy_optional "darkness_road_climax_remake_bpm180.mp3" \
    "$AUDIO_DIR/music/darkness_road_climax_remake_bpm180.mp3"

# Extract the named race-event cues by original archive filename. The ZIP is
# checked in at repository root; source members are extracted without edits.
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
        local destination="$AUDIO_DIR/race_events/$cue.mp3"
        local selected
        selected="$(choose_entry "$pattern" || true)"
        if [[ -n "$selected" ]]; then
            unzip -p "$RACE_ZIP" "$selected" > "$destination"
            USED_ENTRIES+=("$selected")
            printf '%s <- %s\n' "$cue" "$selected" | tee -a "$RACE_MANIFEST"
            echo "Staged race cue: $selected -> $destination"
        else
            rm -f "$destination"
            printf '%s <- NOT FOUND (silent fallback)\n' "$cue" | tee -a "$RACE_MANIFEST"
            echo "::warning::No MP3 filename matched '$cue'; cue stays silent"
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
    echo "::warning::Race jingle ZIP not found; race-event cues stay silent"
    printf 'Race event archive missing; all cues silent.\n' > "$RACE_MANIFEST"
fi

# The starter vehicle is checked into Git in losslessly-compressed form.
PLAYER_MODEL="$MODEL_DIR/player_car.glb"
MODEL_ARCHIVE="$MODEL_DIR/player_car.glb.xz"
if [[ -s "$PLAYER_MODEL" ]]; then
    echo "Using checked-in GLB: $PLAYER_MODEL"
elif [[ -s "$MODEL_ARCHIVE" ]]; then
    TEMP_MODEL="$PLAYER_MODEL.tmp"
    if xz -t "$MODEL_ARCHIVE" && xz -dc "$MODEL_ARCHIVE" > "$TEMP_MODEL" &&
       [[ "$(od -An -t x1 -N4 "$TEMP_MODEL" | tr -d ' \n')" == "676c5446" ]]; then
        mv "$TEMP_MODEL" "$PLAYER_MODEL"
        echo "Expanded lossless model archive -> $PLAYER_MODEL"
    else
        rm -f "$TEMP_MODEL"
        echo "::warning::Compressed GLB invalid; primitive vehicle fallback will be used"
    fi
else
    echo "::warning::Starter GLB missing; primitive vehicle fallback will be used"
fi

echo "Asset staging complete. Audio sources are copied unchanged; MP3 music is streamed at runtime."
