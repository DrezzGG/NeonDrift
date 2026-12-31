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
# Tire skid attribution: “Car tire squeal skid loop” by audible-edge (Tom Haigh), OpenGameArt.org.
# Source: https://opengameart.org/content/car-tire-squeal-skid-loop
# License: CC-BY 3.0 — https://creativecommons.org/licenses/by/3.0/ (unchanged WAV).
for index in 0 1 2 3 4 5; do
    copy_optional "loop_${index}.wav" "$AUDIO_DIR/engine/loop_${index}.wav"
done
copy_optional "tires_squal_loop.wav" "$AUDIO_DIR/sfx/tires_squal_loop.wav"

# Scribe's CC0 SuperTuxKart collection remains a non-autoplay source bank.
# It is not a single game sound; only map clips after their boundaries are identified.
copy_optional "sfx kart game.mp3" "$AUDIO_DIR/sfxbank/sfx_kart_game.mp3"

# CC0 MintoDog menu and drift tracks.
copy_optional "racing_game_menu_bpm165.mp3" "$AUDIO_DIR/music/racing_game_menu_bpm165.mp3"
copy_optional "darkness_road_climax_remake_bpm180.mp3" "$AUDIO_DIR/music/darkness_road_climax_remake_bpm180.mp3"

# Kenney Car Kit: stage the requested GLB and its colormap without conversion.
KENNEY_ZIP="$ROOT/kenney_car-kit.zip"
if [[ -f "$KENNEY_ZIP" ]]; then
    unzip -tq "$KENNEY_ZIP"
    KENNEY_ENTRIES="$(unzip -Z1 "$KENNEY_ZIP")"
    MODEL_ENTRY="$(printf '%s\n' "$KENNEY_ENTRIES" | grep -iE '(^|/)Models/GLB format/hatchback-sports\.glb$' | head -n 1 || true)"
    TEXTURE_ENTRY="$(printf '%s\n' "$KENNEY_ENTRIES" | grep -iE '(^|/)Textures/colormap\.png$' | head -n 1 || true)"
    if [[ -z "$MODEL_ENTRY" || -z "$TEXTURE_ENTRY" ]]; then
        echo "::error::kenney_car-kit.zip is missing hatchback-sports.glb or Textures/colormap.png"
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
    python3 - "$MODEL_DIR/hatchback-sports.glb" "$MODEL_DIR/Textures/colormap.png" <<'PY'
import json, os, struct, sys
model_path, texture_path = sys.argv[1:3]
data = open(model_path, "rb").read()
if len(data) < 20 or data[:4] != b"glTF":
    raise SystemExit("Invalid GLB header")
chunk_len, chunk_type = struct.unpack_from("<II", data, 12)
if chunk_type != 0x4E4F534A or 20 + chunk_len > len(data):
    raise SystemExit("GLB JSON chunk missing or invalid")
doc = json.loads(data[20:20+chunk_len].decode("utf-8"))
image_uris = [image.get("uri", "") for image in doc.get("images", [])]
if "Textures/colormap.png" not in image_uris:
    raise SystemExit("GLB does not reference the expected Textures/colormap.png")
if not os.path.isfile(texture_path) or os.path.getsize(texture_path) == 0:
    raise SystemExit("GLB colormap texture file is missing or empty")
primitives = [primitive for mesh in doc.get("meshes", [])
              for primitive in mesh.get("primitives", [])]
if not primitives or any("TEXCOORD_0" not in primitive.get("attributes", {})
                         for primitive in primitives):
    raise SystemExit("GLB mesh is missing TEXCOORD_0 UV coordinates")
print("GLB image URI:", image_uris)
print("Verified", len(primitives), "mesh primitives with TEXCOORD_0 and staged colormap.")
PY

    # Stage all 25 complete vehicle models from Kenney Car Kit 3.1.
    CAR_MODEL_NAMES=(
        ambulance delivery-flat delivery firetruck garbage-truck
        hatchback-sports kart-oobi kart-oodi kart-ooli kart-oopi kart-oozi
        police race-future race sedan-sports sedan suv-luxury suv taxi
        tractor-police tractor-shovel tractor truck-flat truck van
    )
    CAR_MODEL_DIR="$MODEL_DIR/cars"
    mkdir -p "$CAR_MODEL_DIR/Textures"
    CAR_TEXTURE_ENTRY="$(grep -iF 'Models/GLB format/Textures/colormap.png' <<< "$KENNEY_ENTRIES" | head -n 1 || true)"
    if [[ -z "$CAR_TEXTURE_ENTRY" ]]; then
        echo "::error::Kenney Car Kit is missing the shared GLB colormap texture"
        exit 1
    fi
    unzip -p "$KENNEY_ZIP" "$CAR_TEXTURE_ENTRY" > "$CAR_MODEL_DIR/Textures/colormap.png"
    [[ "$(od -An -t x1 -N8 "$CAR_MODEL_DIR/Textures/colormap.png" | tr -d ' \\n')" == "89504e470d0a1a0a" ]]

    CAR_MANIFEST="$MODEL_DIR/car_models_manifest.txt"
    : > "$CAR_MANIFEST"
    for model_name in "${CAR_MODEL_NAMES[@]}"; do
        model_entry="$(grep -iF "Models/GLB format/${model_name}.glb" <<< "$KENNEY_ENTRIES" | head -n 1 || true)"
        if [[ -z "$model_entry" ]]; then
            echo "::error::Kenney Car Kit is missing vehicle model: ${model_name}.glb"
            exit 1
        fi
        model_output="$CAR_MODEL_DIR/${model_name}.glb"
        unzip -p "$KENNEY_ZIP" "$model_entry" > "$model_output"
        [[ "$(od -An -t x1 -N4 "$model_output" | tr -d ' \\n')" == "676c5446" ]]
        echo "${model_name}.glb" >> "$CAR_MANIFEST"
        echo "Staged vehicle: $model_name"
    done
    echo "Staged ${#CAR_MODEL_NAMES[@]} Kenney vehicle models with the shared colormap."
else
    echo "::warning::kenney_car-kit.zip missing; legacy player model fallback may be used."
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

# Extract the complete Kenney Mobile Controls pack; keep its license file intact.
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
    echo "--- Mobile-control images (first 120) ---"
    grep -Ei '\.(png|webp|jpe?g)$' "$CONTROLS_MANIFEST" | head -n 120 || true
    if [[ -f "$CONTROLS_DIR/License.txt" ]]; then
        echo "--- Mobile Controls license ---"
        sed -n '1,80p' "$CONTROLS_DIR/License.txt"
    fi
else
    echo "::warning::mobile-controls-1.0.zip not found; touch controls will use drawn fallback buttons."
    : > "$CONTROLS_MANIFEST"
fi


# Stage a deliberately small selection from the four nested Kenney City Kit packs.
# The outer assetpack.zip is an archive of archives; preserve source GLBs and textures.
ASSET_PACK="$ROOT/assetpack.zip"
CITY_DIR="$ANDROID_ASSETS/citykit"
CITY_MANIFEST="$ANDROID_ASSETS/citykit_manifest.txt"
: > "$CITY_MANIFEST"
if [[ -f "$ASSET_PACK" ]]; then
    unzip -tq "$ASSET_PACK"
    CITY_TMP="$(mktemp -d)"
    trap 'rm -rf "$CITY_TMP"' EXIT

    stage_citykit_pack() {
        local nested_zip="$1"
        local pack_name="$2"
        shift 2
        local nested_path="$CITY_TMP/$nested_zip"
        local entries texture_entry license_entry model_name model_entry destination
        local pack_dir="$CITY_DIR/$pack_name"

        unzip -p "$ASSET_PACK" "$nested_zip" > "$nested_path"
        if [[ ! -s "$nested_path" ]]; then
            echo "::error::Could not extract nested City Kit archive: $nested_zip"
            exit 1
        fi
        unzip -tq "$nested_path"
        entries="$(unzip -Z1 "$nested_path")"
        texture_entry="$(printf '%s\n' "$entries" | grep -iE '^Models/GLB format/Textures/colormap\.png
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


# Inventory the nested City Kit archives without extracting the full commercial packs.
# The next map-staging milestone will select only the GLBs/textures used in-game.
ASSET_PACK="$ROOT/assetpack.zip"
MAP_PACK_INVENTORY="$ANDROID_ASSETS/map_pack_inventory.txt"
: > "$MAP_PACK_INVENTORY"
if [[ -s "$ASSET_PACK" ]]; then
    echo "Inspecting nested map asset pack: $ASSET_PACK"
    unzip -tq "$ASSET_PACK"
    MAP_TMP="$(mktemp -d)"
    mapfile -t PACK_ENTRIES < <(unzip -Z1 "$ASSET_PACK" | LC_ALL=C sort)
    printf "assetpack.zip (%s bytes)\n" "$(stat -c "%s" "$ASSET_PACK")" | tee -a "$MAP_PACK_INVENTORY"
    archive_index=0
    for nested_entry in "${PACK_ENTRIES[@]}"; do
        nested_lower="${nested_entry,,}"
        case "$nested_lower" in
            *.zip)
                nested_file="$MAP_TMP/nested-$archive_index.zip"
                unzip -p "$ASSET_PACK" "$nested_entry" > "$nested_file"
                unzip -tq "$nested_file"
                nested_entries="$(unzip -Z1 "$nested_file" | LC_ALL=C sort)"
                glb_count=0
                texture_count=0
                printf "\n[%s]\n" "$nested_entry" | tee -a "$MAP_PACK_INVENTORY"
                while IFS= read -r nested_asset; do
                    [[ -n "$nested_asset" ]] || continue
                    lower_asset="${nested_asset,,}"
                    case "$lower_asset" in
                        *.glb|*.gltf)
                            glb_count=$((glb_count + 1))
                            printf "GLB  %s\n" "$nested_asset" >> "$MAP_PACK_INVENTORY"
                            ;;
                        *.png|*.jpg|*.jpeg|*.webp)
                            texture_count=$((texture_count + 1))
                            printf "TEX  %s\n" "$nested_asset" >> "$MAP_PACK_INVENTORY"
                            ;;
                    esac
                done <<< "$nested_entries"
                printf "Counts: GLB=%s textures=%s\n" "$glb_count" "$texture_count" | tee -a "$MAP_PACK_INVENTORY"
                archive_index=$((archive_index + 1))
                ;;
        esac
    done
    rm -rf "$MAP_TMP"
    echo "--- Map kit inventory (first 220 lines) ---"
    sed -n "1,220p" "$MAP_PACK_INVENTORY"
else
    echo "::warning::assetpack.zip missing; map selection will use procedural fallbacks."
    printf "assetpack.zip missing\n" > "$MAP_PACK_INVENTORY"
fi

echo "Asset staging complete."
 | head -n 1 || true)"
        if [[ -z "$texture_entry" ]]; then
            echo "::error::Missing GLB colormap in $nested_zip"
            exit 1
        fi

        mkdir -p "$pack_dir/Textures" "$CITY_DIR/licenses"
        unzip -p "$nested_path" "$texture_entry" > "$pack_dir/Textures/colormap.png"
        [[ "$(od -An -t x1 -N8 "$pack_dir/Textures/colormap.png" | tr -d ' \n')" == "89504e470d0a1a0a" ]]
        printf '%s/Textures/colormap.png\n' "$pack_name" >> "$CITY_MANIFEST"

        license_entry="$(printf '%s\n' "$entries" | grep -iE '(^|/)License\.txt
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


# Inventory the nested City Kit archives without extracting the full commercial packs.
# The next map-staging milestone will select only the GLBs/textures used in-game.
ASSET_PACK="$ROOT/assetpack.zip"
MAP_PACK_INVENTORY="$ANDROID_ASSETS/map_pack_inventory.txt"
: > "$MAP_PACK_INVENTORY"
if [[ -s "$ASSET_PACK" ]]; then
    echo "Inspecting nested map asset pack: $ASSET_PACK"
    unzip -tq "$ASSET_PACK"
    MAP_TMP="$(mktemp -d)"
    mapfile -t PACK_ENTRIES < <(unzip -Z1 "$ASSET_PACK" | LC_ALL=C sort)
    printf "assetpack.zip (%s bytes)\n" "$(stat -c "%s" "$ASSET_PACK")" | tee -a "$MAP_PACK_INVENTORY"
    archive_index=0
    for nested_entry in "${PACK_ENTRIES[@]}"; do
        nested_lower="${nested_entry,,}"
        case "$nested_lower" in
            *.zip)
                nested_file="$MAP_TMP/nested-$archive_index.zip"
                unzip -p "$ASSET_PACK" "$nested_entry" > "$nested_file"
                unzip -tq "$nested_file"
                nested_entries="$(unzip -Z1 "$nested_file" | LC_ALL=C sort)"
                glb_count=0
                texture_count=0
                printf "\n[%s]\n" "$nested_entry" | tee -a "$MAP_PACK_INVENTORY"
                while IFS= read -r nested_asset; do
                    [[ -n "$nested_asset" ]] || continue
                    lower_asset="${nested_asset,,}"
                    case "$lower_asset" in
                        *.glb|*.gltf)
                            glb_count=$((glb_count + 1))
                            printf "GLB  %s\n" "$nested_asset" >> "$MAP_PACK_INVENTORY"
                            ;;
                        *.png|*.jpg|*.jpeg|*.webp)
                            texture_count=$((texture_count + 1))
                            printf "TEX  %s\n" "$nested_asset" >> "$MAP_PACK_INVENTORY"
                            ;;
                    esac
                done <<< "$nested_entries"
                printf "Counts: GLB=%s textures=%s\n" "$glb_count" "$texture_count" | tee -a "$MAP_PACK_INVENTORY"
                archive_index=$((archive_index + 1))
                ;;
        esac
    done
    rm -rf "$MAP_TMP"
    echo "--- Map kit inventory (first 220 lines) ---"
    sed -n "1,220p" "$MAP_PACK_INVENTORY"
else
    echo "::warning::assetpack.zip missing; map selection will use procedural fallbacks."
    printf "assetpack.zip missing\n" > "$MAP_PACK_INVENTORY"
fi

echo "Asset staging complete."
 | head -n 1 || true)"
        if [[ -n "$license_entry" ]]; then
            unzip -p "$nested_path" "$license_entry" > "$CITY_DIR/licenses/$pack_name-License.txt"
            printf 'licenses/%s-License.txt\n' "$pack_name" >> "$CITY_MANIFEST"
        fi

        for model_name in "$@"; do
            model_entry="$(printf '%s\n' "$entries" | grep -iFx "Models/GLB format/$model_name" | head -n 1 || true)"
            if [[ -z "$model_entry" ]]; then
                echo "::error::City Kit model missing from $nested_zip: $model_name"
                exit 1
            fi
            destination="$pack_dir/$model_name"
            unzip -p "$nested_path" "$model_entry" > "$destination"
            [[ "$(od -An -t x1 -N4 "$destination" | tr -d ' \n')" == "676c5446" ]]
            printf '%s/%s\n' "$pack_name" "$model_name" >> "$CITY_MANIFEST"
            echo "Staged City Kit asset: $pack_name/$model_name"
        done
    }

    stage_citykit_pack "kenney_city-kit-commercial_2.1.zip" "commercial" \
        "building-a.glb" "building-f.glb" "building-skyscraper-a.glb"
    stage_citykit_pack "kenney_city-kit-industrial_2.0.zip" "industrial" \
        "building-b.glb" "shipping-container-a.glb"
    stage_citykit_pack "kenney_city-kit-roads.zip" "roads" \
        "road-straight.glb" "road-crossroad.glb" "road-roundabout.glb" \
        "construction-cone.glb" "construction-barrier.glb" \
        "traffic-light-object-vertical.glb" "light-square.glb"
    stage_citykit_pack "kenney_city-kit-suburban_20.zip" "suburban" \
        "building-type-a.glb" "tree-large.glb" "tree-small.glb" "fence.glb"

    sort -o "$CITY_MANIFEST" "$CITY_MANIFEST"
    echo "Staged $(grep -c '\.glb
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


# Inventory the nested City Kit archives without extracting the full commercial packs.
# The next map-staging milestone will select only the GLBs/textures used in-game.
ASSET_PACK="$ROOT/assetpack.zip"
MAP_PACK_INVENTORY="$ANDROID_ASSETS/map_pack_inventory.txt"
: > "$MAP_PACK_INVENTORY"
if [[ -s "$ASSET_PACK" ]]; then
    echo "Inspecting nested map asset pack: $ASSET_PACK"
    unzip -tq "$ASSET_PACK"
    MAP_TMP="$(mktemp -d)"
    mapfile -t PACK_ENTRIES < <(unzip -Z1 "$ASSET_PACK" | LC_ALL=C sort)
    printf "assetpack.zip (%s bytes)\n" "$(stat -c "%s" "$ASSET_PACK")" | tee -a "$MAP_PACK_INVENTORY"
    archive_index=0
    for nested_entry in "${PACK_ENTRIES[@]}"; do
        nested_lower="${nested_entry,,}"
        case "$nested_lower" in
            *.zip)
                nested_file="$MAP_TMP/nested-$archive_index.zip"
                unzip -p "$ASSET_PACK" "$nested_entry" > "$nested_file"
                unzip -tq "$nested_file"
                nested_entries="$(unzip -Z1 "$nested_file" | LC_ALL=C sort)"
                glb_count=0
                texture_count=0
                printf "\n[%s]\n" "$nested_entry" | tee -a "$MAP_PACK_INVENTORY"
                while IFS= read -r nested_asset; do
                    [[ -n "$nested_asset" ]] || continue
                    lower_asset="${nested_asset,,}"
                    case "$lower_asset" in
                        *.glb|*.gltf)
                            glb_count=$((glb_count + 1))
                            printf "GLB  %s\n" "$nested_asset" >> "$MAP_PACK_INVENTORY"
                            ;;
                        *.png|*.jpg|*.jpeg|*.webp)
                            texture_count=$((texture_count + 1))
                            printf "TEX  %s\n" "$nested_asset" >> "$MAP_PACK_INVENTORY"
                            ;;
                    esac
                done <<< "$nested_entries"
                printf "Counts: GLB=%s textures=%s\n" "$glb_count" "$texture_count" | tee -a "$MAP_PACK_INVENTORY"
                archive_index=$((archive_index + 1))
                ;;
        esac
    done
    rm -rf "$MAP_TMP"
    echo "--- Map kit inventory (first 220 lines) ---"
    sed -n "1,220p" "$MAP_PACK_INVENTORY"
else
    echo "::warning::assetpack.zip missing; map selection will use procedural fallbacks."
    printf "assetpack.zip missing\n" > "$MAP_PACK_INVENTORY"
fi

echo "Asset staging complete."
 "$CITY_MANIFEST") City Kit GLBs across four packs."
    echo "--- City Kit license notes ---"
    for license in "$CITY_DIR"/licenses/*-License.txt; do
        [[ -f "$license" ]] && { echo "[$license]"; sed -n '1,24p' "$license"; }
    done
else
    echo "::warning::assetpack.zip is missing; City Kit maps will use their procedural fallback geometry."
fi

# Extract the actual named race cues without editing their audio data.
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


# Inventory the nested City Kit archives without extracting the full commercial packs.
# The next map-staging milestone will select only the GLBs/textures used in-game.
ASSET_PACK="$ROOT/assetpack.zip"
MAP_PACK_INVENTORY="$ANDROID_ASSETS/map_pack_inventory.txt"
: > "$MAP_PACK_INVENTORY"
if [[ -s "$ASSET_PACK" ]]; then
    echo "Inspecting nested map asset pack: $ASSET_PACK"
    unzip -tq "$ASSET_PACK"
    MAP_TMP="$(mktemp -d)"
    mapfile -t PACK_ENTRIES < <(unzip -Z1 "$ASSET_PACK" | LC_ALL=C sort)
    printf "assetpack.zip (%s bytes)\n" "$(stat -c "%s" "$ASSET_PACK")" | tee -a "$MAP_PACK_INVENTORY"
    archive_index=0
    for nested_entry in "${PACK_ENTRIES[@]}"; do
        nested_lower="${nested_entry,,}"
        case "$nested_lower" in
            *.zip)
                nested_file="$MAP_TMP/nested-$archive_index.zip"
                unzip -p "$ASSET_PACK" "$nested_entry" > "$nested_file"
                unzip -tq "$nested_file"
                nested_entries="$(unzip -Z1 "$nested_file" | LC_ALL=C sort)"
                glb_count=0
                texture_count=0
                printf "\n[%s]\n" "$nested_entry" | tee -a "$MAP_PACK_INVENTORY"
                while IFS= read -r nested_asset; do
                    [[ -n "$nested_asset" ]] || continue
                    lower_asset="${nested_asset,,}"
                    case "$lower_asset" in
                        *.glb|*.gltf)
                            glb_count=$((glb_count + 1))
                            printf "GLB  %s\n" "$nested_asset" >> "$MAP_PACK_INVENTORY"
                            ;;
                        *.png|*.jpg|*.jpeg|*.webp)
                            texture_count=$((texture_count + 1))
                            printf "TEX  %s\n" "$nested_asset" >> "$MAP_PACK_INVENTORY"
                            ;;
                    esac
                done <<< "$nested_entries"
                printf "Counts: GLB=%s textures=%s\n" "$glb_count" "$texture_count" | tee -a "$MAP_PACK_INVENTORY"
                archive_index=$((archive_index + 1))
                ;;
        esac
    done
    rm -rf "$MAP_TMP"
    echo "--- Map kit inventory (first 220 lines) ---"
    sed -n "1,220p" "$MAP_PACK_INVENTORY"
else
    echo "::warning::assetpack.zip missing; map selection will use procedural fallbacks."
    printf "assetpack.zip missing\n" > "$MAP_PACK_INVENTORY"
fi

echo "Asset staging complete."
