#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ANDROID_ASSETS="$ROOT/app/src/main/assets"
AUDIO_DIR="$ANDROID_ASSETS/audio"
MODEL_DIR="$ANDROID_ASSETS/models"
UI_DIR="$ANDROID_ASSETS/ui"

mkdir -p "$AUDIO_DIR/engine" "$AUDIO_DIR/sfx" "$AUDIO_DIR/sfxbank" \
         "$AUDIO_DIR/unclassified" "$AUDIO_DIR/music" "$AUDIO_DIR/race_events" \
         "$MODEL_DIR" "$UI_DIR"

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

# CC BY 3.0 tire skid audio. Keep the original WAV bytes unchanged.
copy_optional "tires_squal_loop.wav" "$AUDIO_DIR/sfx/tires_squal_loop.wav"

# Scribe's CC0 SuperTuxKart collection remains a source bank, not a one-shot.
# Do not auto-play it until individual effect boundaries and identities are verified.
copy_optional "sfx kart game.mp3" "$AUDIO_DIR/sfxbank/sfx_kart_game.mp3"

# CC0 menu and drift tracks by MintoDog.
copy_optional "racing_game_menu_bpm165.mp3" "$AUDIO_DIR/music/racing_game_menu_bpm165.mp3"
copy_optional "darkness_road_climax_remake_bpm180.mp3" "$AUDIO_DIR/music/darkness_road_climax_remake_bpm180.mp3"

# Kenney Car Kit: stage the requested GLB and colormap by archive member path.
KENNEY_ZIP="$ROOT/kenney_car-kit.zip"
if [[ -f "$KENNEY_ZIP" ]]; then
    unzip -tq "$KENNEY_ZIP"
    KENNEY_ENTRIES="$(unzip -Z1 "$KENNEY_ZIP")"
    MODEL_ENTRY="$(printf '%s\n' "$KENNEY_ENTRIES" | grep -iE '(^|/)Models/GLB format/hatchback-sports\.glb$' | head -n 1 || true)"
    TEXTURE_ENTRY="$(printf '%s\n' "$KENNEY_ENTRIES" | grep -iE '(^|/)Textures/colormap\.png$' | head -n 1 || true)"
    if [[ -z "$MODEL_ENTRY" || -z "$TEXTURE_ENTRY" ]]; then
        echo "::error::kenney_car-kit.zip is missing Models/GLB format/hatchback-sports.glb or Textures/colormap.png"
        exit 1
    fi
    mkdir -p "$MODEL_DIR/Textures"
    unzip -p "$KENNEY_ZIP" "$MODEL_ENTRY" > "$MODEL_DIR/hatchback-sports.glb"
    unzip -p "$KENNEY_ZIP" "$TEXTURE_ENTRY" > "$MODEL_DIR/Textures/colormap.png"
    [[ "$(od -An -t x1 -N4 "$MODEL_DIR/hatchback-sports.glb" | tr -d ' \n')" == "676c5446" ]]
    [[ "$(od -An -t x1 -N8 "$MODEL_DIR/Textures/colormap.png" | tr -d ' \n')" == "89504e470d0a1a0a" ]]
    {
        printf 'model_entry=%s\n' "$MODEL_ENTRY"
        printf 'model_output=models/hatchback-sports.glb\n'
        printf 'texture_entry=%s\n' "$TEXTURE_ENTRY"
        printf 'texture_output=models/Textures/colormap.png\n'
    } | tee "$MODEL_DIR/source_manifest.txt"
    echo "Kenney hatchback-sports GLB and colormap staged unchanged."
    python3 - "$MODEL_DIR/hatchback-sports.glb" <<'PY'
import json, struct, sys
path = sys.argv[1]
with open(path, "rb") as f:
    data = f.read()
if len(data) < 20 or data[:4] != b"glTF":
    raise SystemExit("Invalid GLB header")
length, chunk_type = struct.unpack_from("<II", data, 12)
if chunk_type != 0x4E4F534A or 20 + length > len(data):
    raise SystemExit("GLB JSON chunk missing or invalid")
doc = json.loads(data[20:20+length].decode("utf-8"))
for image in doc.get("images", []):
    print("GLB image:", image.get("uri", "(embedded)"), image.get("mimeType", ""))
for mesh in doc.get("meshes", []):
    for primitive in mesh.get("primitives", []):
        print("GLB primitive attributes:", ",".join(primitive.get("attributes", {}).keys()),
              "material:", primitive.get("material", "(default)"))
PY
else
    echo "::warning::kenney_car-kit.zip missing; using legacy player model fallback if present."
    PLAYER_MODEL="$MODEL_DIR/player_car.glb"
    MODEL_ARCHIVE="$MODEL_DIR/player_car.glb.xz"
    if [[ ! -s "$PLAYER_MODEL" && -s "$MODEL_ARCHIVE" ]]; then
        TEMP_MODEL="$PLAYER_MODEL.tmp"
        if xz -t "$MODEL_ARCHIVE" && xz -dc "$MODEL_ARCHIVE" > "$TEMP_MODEL" &&
           [[ "$(od -An -t x1 -N4 "$TEMP_MODEL" | tr -d ' \n')" == "676c5446" ]]; then
            mv "$TEMP_MODEL" "$PLAYER_MODEL"
        else
            rm -f "$TEMP_MODEL"
        fi
    fi
fi

# Preserve the complete provided touch-control pack in Android assets.
CONTROLS_ZIP="$ROOT/mobile-controls-1.0.zip"
CONTROLS_DIR="$UI_DIR/mobile_controls"
CONTROLS_MANIFEST="$UI_DIR/mobile_controls_manifest.txt"
if [[ -f "$CONTROLS_ZIP" ]]; then
    unzip -tq "$CONTROLS_ZIP"
    rm -rf "$CONTROLS_DIR"
    mkdir -p "$CONTROLS_DIR"
    unzip -oq "$CONTROLS_ZIP" -d "$CONTROLS_DIR"
    find "$CONTROLS_DIR" -type f -printf '%P\n' | sort > "$CONTROLS_MANIFEST"
    echo "Mobile controls staged: $(wc -l < "$CONTROLS_MANIFEST") files"
    echo "--- Mobile-control image assets (first 120) ---"
    grep -Ei '\\.(png|webp|jpe?g)
    while IFS= read -r doc; do
        case "${doc,,}" in
            *.txt|*.md|*license*|*readme*)
                echo "--- mobile-controls metadata: $doc ---"
                sed -n '1,120p' "$CONTROLS_DIR/$doc" || true
                ;;
        esac
    done < "$CONTROLS_MANIFEST"
else
    echo "::warning::mobile-controls-1.0.zip not found; touch controls will use drawn fallback buttons."
fi

# Extract the named race-event cues by original archive filename.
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
            for item in "${USED_ENTRIES[@]}"; do [[ "$item" == "$entry" ]] && used=1; done
            [[ "$used" -eq 0 ]] || continue
            if [[ "$lower" =~ $pattern ]]; then printf '%s' "$entry"; return 0; fi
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
        else
            rm -f "$destination"
            printf '%s <- NOT FOUND (silent fallback)\n' "$cue" | tee -a "$RACE_MANIFEST"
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

echo "Asset staging complete."
 "$CONTROLS_MANIFEST" | head -n 120 || true
    while IFS= read -r doc; do
        case "${doc,,}" in
            *.txt|*.md|*license*|*readme*)
                echo "--- mobile-controls metadata: $doc ---"
                sed -n '1,120p' "$CONTROLS_DIR/$doc" || true
                ;;
        esac
    done < "$CONTROLS_MANIFEST"
else
    echo "::warning::mobile-controls-1.0.zip not found; touch controls will use drawn fallback buttons."
fi

# Extract the named race-event cues by original archive filename.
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
            for item in "${USED_ENTRIES[@]}"; do [[ "$item" == "$entry" ]] && used=1; done
            [[ "$used" -eq 0 ]] || continue
            if [[ "$lower" =~ $pattern ]]; then printf '%s' "$entry"; return 0; fi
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
        else
            rm -f "$destination"
            printf '%s <- NOT FOUND (silent fallback)\n' "$cue" | tee -a "$RACE_MANIFEST"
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

echo "Asset staging complete."
