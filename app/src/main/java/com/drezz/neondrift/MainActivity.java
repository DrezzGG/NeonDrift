package com.drezz.neondrift;

import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.BitmapDrawable;
import android.graphics.drawable.GradientDrawable;
import android.content.res.ColorStateList;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.SeekBar;
import android.widget.CheckBox;

import com.google.androidgamesdk.GameActivity;

import java.io.InputStream;

public final class MainActivity extends GameActivity {
    private static final String[] VEHICLE_IDS = {
            "ambulance", "delivery-flat", "delivery", "firetruck", "garbage-truck",
            "hatchback-sports", "kart-oobi", "kart-oodi", "kart-ooli", "kart-oopi",
            "kart-oozi", "police", "race-future", "race", "sedan-sports", "sedan",
            "suv-luxury", "suv", "taxi", "tractor-police", "tractor-shovel",
            "tractor", "truck-flat", "truck", "van"
    };
    private static final String[] VEHICLE_LABELS = {
            "Ambulance", "Delivery Flatbed", "Delivery Van", "Fire Truck", "Garbage Truck",
            "Sports Hatchback", "Kart Oobi", "Kart Oodi", "Kart Ooli", "Kart Oopi",
            "Kart Oozi", "Police Car", "Future Racer", "Race Car", "Sports Sedan",
            "Sedan", "Luxury SUV", "SUV", "Taxi", "Police Tractor", "Shovel Tractor",
            "Tractor", "Flatbed Truck", "Truck", "Van"
    };
    private static final String[] MAP_LABELS = {
            "INFINITY FLAT SANDBOX",
            "RACE MAP",
            "INFINITY PROCEDURAL GENERATION SANDBOX"
    };
    private static final String[] DRIVE_MODE_LABELS = {
            "FREE ROAM", "TIME ATTACK • 60s", "DRIFT SCORE"
    };
    private static final int COIN_SCORE_STEP = 2500;
    private static final int DRIFT_MISSION_TARGET = 5000;
    private static final int MISSION_COMBO_TARGET = 5;
    private static final int MISSION_SPEED_TARGET_KPH = 80;
    private static final int MISSION_REWARD_COINS = 5;
    private static final int MISSION_MASK_ALL = 0x07;
    private static final int TIME_ATTACK_MILLIS = 60000;
    private static final String[] PAINT_LABELS = {
            "FACTORY", "ELECTRIC BLUE", "CRIMSON", "VIOLET", "GOLD", "PEARL WHITE"
    };
    private static final int[] PAINT_COSTS = {0, 4, 4, 5, 5, 5};
    private static final String[] WHEEL_LABELS = {
            "FACTORY", "SILVER", "GOLD", "CYAN", "GUNMETAL"
    };
    private static final int[] WHEEL_COSTS = {0, 3, 4, 4, 4};
    private static final String[] NEON_LABELS = {
            "OFF", "CYAN", "PINK", "AMBER", "GREEN"
    };
    private static final int[] NEON_COSTS = {0, 3, 4, 4, 4};
    private static final int MAX_UPGRADE_LEVEL = 3;

    private boolean nativeLibraryLoaded;
    private boolean drivingStarted;
    private int selectedCarIndex = 5;
    private int selectedMapIndex = 1;
    private int selectedDriveMode;
    private int bestDriftScore;
    private int coinBalance;
    private int coinsAwardedThisRun;
    private int missionMask;
    private boolean missionRewardClaimed;
    private int selectedPaintIndex;
    private int selectedWheelIndex;
    private int selectedNeonIndex;
    private int paintUnlockMask = 1;
    private int wheelUnlockMask = 1;
    private int neonUnlockMask = 1;
    private int engineUpgradeLevel;
    private int gripUpgradeLevel;
    private FrameLayout menuOverlay;
    private FrameLayout modalOverlay;
    private TextView menuSelectedVehicle;
    private TextView menuSelectedMap;
    private TextView menuSelectedMode;
    private TextView menuMissionStatus;
    private TextView hudStats;
    private Handler hudHandler;
    private final Runnable hudRefreshTask = new Runnable() {
        @Override public void run() {
            if (!drivingStarted || hudStats == null || hudHandler == null) return;
            refreshDriveHud();
            hudHandler.postDelayed(this, 120L);
        }
    };
    private boolean uiPaused;
    private boolean fxaaEnabled = true;
    private boolean msaaEnabled;
    private int shadowQuality = 1;
    private boolean sgsrEnabled;
    private int controlMode; // 0 = directional buttons, 1 = analog steering stick.
    private float analogSteering;
    private FrameLayout controlOverlay;
    private int musicSoundPercent = 72;
    private int gameSoundPercent = 88;
    private float cameraOffsetX;
    private float cameraOffsetZ;
    private float cameraLastX;
    private float cameraLastY;
    private boolean leftPressed;
    private boolean rightPressed;
    private boolean throttlePressed;
    private boolean reversePressed;
    private boolean driftPressed;

    private static native void nativeSetControls(
            float throttle, float brake, float steering, float handbrake);
    private static native void nativeSetCrashStagePath(String path);
    private static native void nativeSelectCar(int index);
    private static native void nativeSelectMap(int index);
    private static native void nativeSelectDriveMode(int index);
    private static native void nativeSetVehicleCustomization(
            int paint, int wheel, int neon, int engineUpgrade, int gripUpgrade);
    private static native int nativeGetDriftScore();
    private static native int nativeGetDriftCombo();
    private static native int nativeGetSpeedKph();
    private static native long nativeGetModeElapsedMillis();
    private static native boolean nativeIsTimeAttackComplete();
    private static native void nativeSetPaused(boolean paused);
    private static native void nativeSetAudioVolumes(float music, float game);
    private static native void nativeSetGraphicsOptions(boolean fxaa, boolean msaa);
    private static native void nativeSetVisualOptions(int shadowQuality, boolean sgsrEnabled);
    private static native void nativeSetCameraOffset(float x, float z);

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        // Install before GameActivity's onCreate/native initialization.
        CrashDiagnostics.installExceptionHandler(this);
        CrashDiagnostics.writeStage(this, "java: MainActivity before native library load");
        try {
            System.loadLibrary("neondrift");
            nativeLibraryLoaded = true;
            nativeSetCrashStagePath(
                    new java.io.File(getFilesDir(), "startup_stage.txt").getAbsolutePath());
            selectedCarIndex = getPreferences(MODE_PRIVATE)
                    .getInt("selected_vehicle", 5);
            selectedCarIndex = Math.max(0, Math.min(
                    VEHICLE_IDS.length - 1, selectedCarIndex));
            nativeSelectCar(selectedCarIndex);
            selectedMapIndex = getPreferences(MODE_PRIVATE).getInt("selected_map", 1);
            selectedMapIndex = Math.max(0, Math.min(MAP_LABELS.length - 1, selectedMapIndex));
            nativeSelectMap(selectedMapIndex);
            selectedDriveMode = getPreferences(MODE_PRIVATE).getInt("drive_mode", 0);
            selectedDriveMode = Math.max(0, Math.min(DRIVE_MODE_LABELS.length - 1, selectedDriveMode));
            nativeSelectDriveMode(selectedDriveMode);
            bestDriftScore = getPreferences(MODE_PRIVATE).getInt("best_drift_score", 0);
            coinBalance = getPreferences(MODE_PRIVATE).getInt("coin_balance", 0);
            missionMask = getPreferences(MODE_PRIVATE).getInt("mission_mask", 0) & MISSION_MASK_ALL;
            missionRewardClaimed = getPreferences(MODE_PRIVATE)
                    .getBoolean("mission_reward_claimed", false);
            selectedPaintIndex = getPreferences(MODE_PRIVATE).getInt("garage_paint", 0);
            selectedWheelIndex = getPreferences(MODE_PRIVATE).getInt("garage_wheel", 0);
            selectedNeonIndex = getPreferences(MODE_PRIVATE).getInt("garage_neon", 0);
            paintUnlockMask = getPreferences(MODE_PRIVATE).getInt("garage_paint_unlocks", 1) | 1;
            wheelUnlockMask = getPreferences(MODE_PRIVATE).getInt("garage_wheel_unlocks", 1) | 1;
            neonUnlockMask = getPreferences(MODE_PRIVATE).getInt("garage_neon_unlocks", 1) | 1;
            engineUpgradeLevel = getPreferences(MODE_PRIVATE).getInt("garage_engine_level", 0);
            gripUpgradeLevel = getPreferences(MODE_PRIVATE).getInt("garage_grip_level", 0);
            selectedPaintIndex = Math.max(0, Math.min(PAINT_LABELS.length - 1, selectedPaintIndex));
            selectedWheelIndex = Math.max(0, Math.min(WHEEL_LABELS.length - 1, selectedWheelIndex));
            selectedNeonIndex = Math.max(0, Math.min(NEON_LABELS.length - 1, selectedNeonIndex));
            engineUpgradeLevel = Math.max(0, Math.min(MAX_UPGRADE_LEVEL, engineUpgradeLevel));
            gripUpgradeLevel = Math.max(0, Math.min(MAX_UPGRADE_LEVEL, gripUpgradeLevel));
            musicSoundPercent = getPreferences(MODE_PRIVATE).getInt("music_volume", 72);
            gameSoundPercent = getPreferences(MODE_PRIVATE).getInt("game_volume", 88);
            fxaaEnabled = getPreferences(MODE_PRIVATE).getBoolean("fxaa_enabled", true);
            msaaEnabled = getPreferences(MODE_PRIVATE).getBoolean("msaa_enabled", false);
            shadowQuality = getPreferences(MODE_PRIVATE).getInt("shadow_quality", 1);
            shadowQuality = Math.max(0, Math.min(2, shadowQuality));
            sgsrEnabled = getPreferences(MODE_PRIVATE).getBoolean("sgsr_enabled", false);
            controlMode = getPreferences(MODE_PRIVATE).getInt("control_mode", 0);
            controlMode = Math.max(0, Math.min(1, controlMode));
            nativeSetAudioVolumes(musicSoundPercent / 100.0f, gameSoundPercent / 100.0f);
            nativeSetGraphicsOptions(fxaaEnabled, msaaEnabled);
            nativeSetVisualOptions(shadowQuality, sgsrEnabled);
            applyGarageCustomization();
        } catch (LinkageError error) {
            CrashDiagnostics.writeStage(this, "java: native library load or JNI setup failed");
            throw error;
        }
        CrashDiagnostics.writeStage(this, "java: native library loaded; before GameActivity super.onCreate");
        super.onCreate(savedInstanceState);
        hudHandler = new Handler(Looper.getMainLooper());
        CrashDiagnostics.writeStage(this, "java: GameActivity super.onCreate completed");
        addMainMenu();
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (nativeLibraryLoaded && !uiPaused) nativeSetPaused(false);
        if (drivingStarted && !uiPaused) startHudUpdates();
        CrashDiagnostics.writeStage(this, "java: Activity resumed");
    }

    @Override
    protected void onPause() {
        stopHudUpdates();
        leftPressed = rightPressed = throttlePressed = false;
        reversePressed = driftPressed = false;
        analogSteering = 0.0f;
        sendControlState();
        if (nativeLibraryLoaded) nativeSetPaused(true);
        super.onPause();
        CrashDiagnostics.writeStage(this, "java: Activity paused");
    }

    @Override
    protected void onDestroy() {
        stopHudUpdates();
        super.onDestroy();
        if (isFinishing()) {
            CrashDiagnostics.writeStage(this, "java: Activity finishing");
        }
    }

    private int dp(float value) {
        return Math.round(value * getResources().getDisplayMetrics().density);
    }

    private ViewGroup decorGroup() {
        View decor = getWindow().getDecorView();
        return decor instanceof ViewGroup ? (ViewGroup) decor : null;
    }

    private void sendControlState() {
        if (!nativeLibraryLoaded) return;
        // Positive steering follows the left-turn convention used by the player controls.
        float steering = controlMode == 1
                ? -analogSteering
                : (leftPressed ? 1.0f : 0.0f) - (rightPressed ? 1.0f : 0.0f);
        nativeSetControls(throttlePressed ? 1.0f : 0.0f,
                reversePressed ? 1.0f : 0.0f, steering,
                driftPressed ? 1.0f : 0.0f);
    }

    private void startHudUpdates() {
        if (hudHandler == null || !drivingStarted || hudStats == null) return;
        hudHandler.removeCallbacks(hudRefreshTask);
        refreshDriveHud();
        hudHandler.postDelayed(hudRefreshTask, 120L);
    }

    private void stopHudUpdates() {
        if (hudHandler != null) hudHandler.removeCallbacks(hudRefreshTask);
    }

    private void refreshDriveHud() {
        if (hudStats == null) return;
        int score = Math.max(0, nativeGetDriftScore());
        int combo = Math.max(1, nativeGetDriftCombo());
        int speed = Math.max(0, nativeGetSpeedKph());
        long elapsed = Math.max(0L, nativeGetModeElapsedMillis());

        if (score > bestDriftScore) {
            bestDriftScore = score;
            getPreferences(MODE_PRIVATE).edit()
                    .putInt("best_drift_score", bestDriftScore).apply();
        }
        if (selectedDriveMode != 0) {
            int rewardTier = score / COIN_SCORE_STEP;
            if (rewardTier > coinsAwardedThisRun) {
                coinBalance += rewardTier - coinsAwardedThisRun;
                coinsAwardedThisRun = rewardTier;
                getPreferences(MODE_PRIVATE).edit()
                        .putInt("coin_balance", coinBalance).apply();
            }
        }
        updateMissionProgress(score, combo, speed);

        String detail;
        if (selectedDriveMode == 1) {
            long remaining = Math.max(0L, TIME_ATTACK_MILLIS - elapsed);
            if (nativeIsTimeAttackComplete()) {
                detail = score >= DRIFT_MISSION_TARGET
                        ? "TIME UP  •  MISSION COMPLETE"
                        : "TIME UP  •  TARGET MISSED";
            } else {
                detail = "T-" + ((remaining + 999L) / 1000L) + "s  •  " +
                        score + " / " + DRIFT_MISSION_TARGET + " PTS";
            }
        } else if (selectedDriveMode == 2) {
            detail = score >= DRIFT_MISSION_TARGET
                    ? "MISSION COMPLETE  •  x" + combo + " COMBO"
                    : "MISSION " + score + " / " + DRIFT_MISSION_TARGET +
                      "  •  x" + combo + " COMBO";
        } else {
            detail = "FREE ROAM";
        }
        hudStats.setText("SPD " + speed + " KM/H  •  " +
                DRIVE_MODE_LABELS[selectedDriveMode] + "\n" + detail +
                "\nMISSIONS " + Integer.bitCount(missionMask) + "/3  •  BANK " +
                coinBalance + "  •  BEST " + bestDriftScore);
    }

    private void updateMissionProgress(int score, int combo, int speed) {
        final int previousMask = missionMask;
        if (score >= DRIFT_MISSION_TARGET) missionMask |= 0x01;
        if (combo >= MISSION_COMBO_TARGET) missionMask |= 0x02;
        if (speed >= MISSION_SPEED_TARGET_KPH) missionMask |= 0x04;
        if (missionMask != previousMask) {
            getPreferences(MODE_PRIVATE).edit()
                    .putInt("mission_mask", missionMask).apply();
            if (menuMissionStatus != null) {
                menuMissionStatus.setText(missionButtonLabel());
            }
        }
        if ((missionMask & MISSION_MASK_ALL) == MISSION_MASK_ALL &&
            !missionRewardClaimed) {
            missionRewardClaimed = true;
            coinBalance += MISSION_REWARD_COINS;
            getPreferences(MODE_PRIVATE).edit()
                    .putInt("coin_balance", coinBalance)
                    .putBoolean("mission_reward_claimed", true)
                    .apply();
        }
    }

    private String missionButtonLabel() {
        return "MISSIONS  •  " + Integer.bitCount(missionMask) + "/3";
    }

    private TextView makeControl(String label, String description, String spriteFile) {
        TextView button = new TextView(this);
        button.setText(label);
        button.setTextColor(Color.WHITE);
        button.setTextSize(8.0f);
        button.setTypeface(Typeface.DEFAULT, Typeface.BOLD);
        button.setGravity(Gravity.CENTER);
        button.setPadding(dp(2), dp(2), dp(2), dp(2));
        button.setContentDescription(description);
        button.setClickable(true);
        button.setFocusable(true);
        button.setElevation(dp(7));

        // Keep the mobile PNG crisp and large inside its touch target.
        boolean spriteLoaded = false;
        if (spriteFile != null) {
            String spritePath = "ui/mobile_controls/Sprites/Style F/Default/" + spriteFile;
            try (InputStream input = getAssets().open(spritePath)) {
                BitmapFactory.Options options = new BitmapFactory.Options();
                options.inPreferredConfig = Bitmap.Config.ARGB_8888;
                options.inScaled = false;
                Bitmap bitmap = BitmapFactory.decodeStream(input, null, options);
                if (bitmap != null) {
                    int iconSize = dp(64);
                    Bitmap scaled = Bitmap.createScaledBitmap(
                            bitmap, iconSize, iconSize, true);
                    if (scaled != bitmap) bitmap.recycle();
                    BitmapDrawable icon = new BitmapDrawable(getResources(), scaled);
                    icon.setFilterBitmap(true);
                    button.setCompoundDrawablesWithIntrinsicBounds(null, icon, null, null);
                    button.setCompoundDrawablePadding(0);
                    spriteLoaded = true;
                }
            } catch (Exception ignored) {
                // A labeled fallback stays usable if an optional PNG is missing.
            }
        }

        GradientDrawable background = new GradientDrawable();
        background.setShape(GradientDrawable.OVAL);
        background.setColor(spriteLoaded
                ? Color.argb(62, 7, 17, 38) : Color.argb(164, 7, 17, 38));
        background.setStroke(dp(1), Color.argb(175, 104, 194, 255));
        button.setBackground(background);
        return button;
    }

    private void addTouchButton(FrameLayout decor, String label, String description,
                                String spriteFile, int gravity, int left, int top,
                                int right, int bottom, Runnable setPressed,
                                Runnable clearPressed) {
        TextView button = makeControl(label, description, spriteFile);
        FrameLayout.LayoutParams layout = new FrameLayout.LayoutParams(dp(86), dp(86), gravity);
        layout.setMargins(dp(left), dp(top), dp(right), dp(bottom));
        decor.addView(button, layout);
        final int[] activePointer = {-1};
        button.setOnTouchListener((view, event) -> {
            switch (event.getActionMasked()) {
                case MotionEvent.ACTION_DOWN:
                    activePointer[0] = event.getPointerId(event.getActionIndex());
                    setPressed.run();
                    sendControlState();
                    view.setAlpha(1.0f);
                    return true;
                case MotionEvent.ACTION_POINTER_DOWN:
                    // Additional fingers can operate the other controls independently.
                    return true;
                case MotionEvent.ACTION_POINTER_UP:
                    if (event.getPointerId(event.getActionIndex()) == activePointer[0]) {
                        activePointer[0] = -1;
                        clearPressed.run();
                        sendControlState();
                        view.setAlpha(0.82f);
                    }
                    return true;
                case MotionEvent.ACTION_UP:
                case MotionEvent.ACTION_CANCEL:
                    activePointer[0] = -1;
                    clearPressed.run();
                    sendControlState();
                    view.setAlpha(0.82f);
                    return true;
                default:
                    return true;
            }
        });
    }

    private void addCameraDragArea() {
        View dragArea = new View(this);
        dragArea.setBackgroundColor(Color.TRANSPARENT);
        dragArea.setClickable(true);
        FrameLayout.LayoutParams params = new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT);
        decorGroup().addView(dragArea, params);
        dragArea.setOnTouchListener((view, event) -> {
            switch (event.getActionMasked()) {
                case MotionEvent.ACTION_DOWN:
                    cameraLastX = event.getRawX();
                    cameraLastY = event.getRawY();
                    return true;
                case MotionEvent.ACTION_MOVE:
                    float currentX = event.getRawX();
                    float currentY = event.getRawY();
                    float dx = currentX - cameraLastX;
                    float dy = currentY - cameraLastY;
                    cameraLastX = currentX;
                    cameraLastY = currentY;
                    // Panning only changes world X/Z. Camera elevation (Y) is native-locked.
                    cameraOffsetX = Math.max(-5.0f, Math.min(5.0f, cameraOffsetX - dx * 0.010f));
                    cameraOffsetZ = Math.max(-5.0f, Math.min(5.0f, cameraOffsetZ + dy * 0.010f));
                    nativeSetCameraOffset(cameraOffsetX, cameraOffsetZ);
                    return true;
                case MotionEvent.ACTION_UP:
                case MotionEvent.ACTION_CANCEL:
                    return true;
                default:
                    return true;
            }
        });
    }

    private GradientDrawable makePanelBackground() {
        GradientDrawable background = new GradientDrawable();
        background.setColor(Color.rgb(17, 28, 42));
        background.setCornerRadius(dp(8));
        background.setStroke(dp(1), Color.rgb(49, 91, 117));
        return background;
    }

    private FrameLayout createModalOverlay(String headingText) {
        ViewGroup root = decorGroup();
        if (!(root instanceof FrameLayout)) return null;
        if (modalOverlay != null && modalOverlay.getParent() instanceof ViewGroup) {
            ((ViewGroup) modalOverlay.getParent()).removeView(modalOverlay);
        }
        FrameLayout overlay = new FrameLayout(this);
        overlay.setBackgroundColor(Color.argb(218, 5, 10, 18));
        overlay.setClickable(true);

        LinearLayout panel = new LinearLayout(this);
        panel.setOrientation(LinearLayout.VERTICAL);
        panel.setPadding(dp(22), dp(18), dp(22), dp(18));
        panel.setBackground(makePanelBackground());

        TextView heading = new TextView(this);
        heading.setText(headingText);
        heading.setTextColor(Color.rgb(236, 247, 255));
        heading.setTextSize(20.0f);
        heading.setTypeface(Typeface.DEFAULT, Typeface.BOLD);
        heading.setGravity(Gravity.CENTER);
        panel.addView(heading, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        ScrollView panelScroll = new ScrollView(this);
        panelScroll.setFillViewport(true);
        panelScroll.addView(panel, new ScrollView.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        int maxPanelHeight = Math.round(
                getResources().getDisplayMetrics().heightPixels * 0.86f);
        FrameLayout.LayoutParams panelParams = new FrameLayout.LayoutParams(
                dp(360), maxPanelHeight, Gravity.CENTER);
        panelParams.setMargins(dp(16), dp(12), dp(16), dp(12));
        overlay.addView(panelScroll, panelParams);
        root.addView(overlay, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        overlay.setTag(panel);
        modalOverlay = overlay;
        return overlay;
    }

    private LinearLayout modalPanel() {
        return modalOverlay != null && modalOverlay.getTag() instanceof LinearLayout
                ? (LinearLayout) modalOverlay.getTag() : null;
    }

    private void addPanelButton(LinearLayout panel, String label, boolean primary,
                                Runnable action) {
        TextView button = makeMenuButton(label, primary);
        LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, dp(42));
        params.topMargin = dp(9);
        panel.addView(button, params);
        button.setOnClickListener(view -> action.run());
    }

    private void showPauseMenu() {
        if (!drivingStarted) return;
        stopHudUpdates();
        uiPaused = true;
        leftPressed = rightPressed = throttlePressed = false;
        reversePressed = driftPressed = false;
        analogSteering = 0.0f;
        sendControlState();
        nativeSetPaused(true);
        createModalOverlay("PAUSED");
        LinearLayout panel = modalPanel();
        if (panel == null) return;
        addPanelButton(panel, "RESUME", true, () -> closeModal(true));
        addPanelButton(panel, missionButtonLabel(), false, this::showMissionsPanel);
        addPanelButton(panel, "GARAGE", false, this::showGaragePanel);
        addPanelButton(panel, "SETTINGS", false, this::showSettingsPanel);
        addPanelButton(panel, "CLOSE", false, () -> closeModal(true));
    }

    private void showMissionsPanel() {
        final boolean resumeAfterPanel = drivingStarted && !uiPaused;
        stopHudUpdates();
        if (drivingStarted) {
            uiPaused = true;
            nativeSetPaused(true);
        }
        createModalOverlay("DRIFT MISSIONS");
        LinearLayout panel = modalPanel();
        if (panel == null) return;

        TextView wallet = new TextView(this);
        wallet.setText("WALLET  •  " + coinBalance + " COINS");
        wallet.setTextColor(Color.rgb(113, 215, 232));
        wallet.setTextSize(12.0f);
        wallet.setTypeface(Typeface.DEFAULT, Typeface.BOLD);
        wallet.setPadding(0, dp(12), 0, dp(8));
        panel.addView(wallet);

        addMissionLine(panel, 0x01, "DRIFT SCORE",
                "Earn " + DRIFT_MISSION_TARGET + " drift points in a run.");
        addMissionLine(panel, 0x02, "COMBO MASTER",
                "Build a drift combo of x" + MISSION_COMBO_TARGET + ".");
        addMissionLine(panel, 0x04, "TOP SPEED",
                "Reach " + MISSION_SPEED_TARGET_KPH + " km/h.");
        TextView reward = new TextView(this);
        reward.setText((missionRewardClaimed ? "REWARD CLAIMED" :
                "COMPLETE ALL 3  •  REWARD +" + MISSION_REWARD_COINS + " COINS"));
        reward.setTextColor(Color.rgb(179, 204, 220));
        reward.setTextSize(10.0f);
        reward.setPadding(0, dp(10), 0, dp(4));
        panel.addView(reward);
        addPanelButton(panel, "CLOSE", true, () -> closeModal(resumeAfterPanel));
    }

    private void showGaragePanel() {
        final boolean resumeAfterPanel = drivingStarted && !uiPaused;
        stopHudUpdates();
        if (drivingStarted) {
            uiPaused = true;
            nativeSetPaused(true);
        }
        buildGaragePanel(resumeAfterPanel);
    }

    private void buildGaragePanel(boolean resumeAfterPanel) {
        createModalOverlay("NEON GARAGE");
        LinearLayout panel = modalPanel();
        if (panel == null) return;
        TextView wallet = new TextView(this);
        wallet.setText("WALLET  •  " + coinBalance + " COINS");
        wallet.setTextColor(Color.rgb(113, 215, 232));
        wallet.setTextSize(12.0f);
        wallet.setTypeface(Typeface.DEFAULT, Typeface.BOLD);
        wallet.setPadding(0, dp(10), 0, dp(6));
        panel.addView(wallet);

        addGarageSection(panel, "BODY PAINT  •  PRESERVE BASE TEXTURE");
        addGarageChoice(panel, PAINT_LABELS, PAINT_COSTS, selectedPaintIndex,
                paintUnlockMask, index -> selectGaragePaint(index, resumeAfterPanel));
        addGarageSection(panel, "WHEEL FINISH");
        addGarageChoice(panel, WHEEL_LABELS, WHEEL_COSTS, selectedWheelIndex,
                wheelUnlockMask, index -> selectGarageWheel(index, resumeAfterPanel));
        addGarageSection(panel, "UNDERGLOW");
        addGarageChoice(panel, NEON_LABELS, NEON_COSTS, selectedNeonIndex,
                neonUnlockMask, index -> selectGarageNeon(index, resumeAfterPanel));

        addGarageSection(panel, "PERFORMANCE  •  MAX LEVEL 3");
        addUpgradeChoice(panel, "ENGINE", engineUpgradeLevel, resumeAfterPanel, true);
        addUpgradeChoice(panel, "GRIP", gripUpgradeLevel, resumeAfterPanel, false);
        TextView note = new TextView(this);
        note.setText("Paint and rim colours are applied over the supplied model textures. Engine and grip upgrades change vehicle handling.");
        note.setTextColor(Color.rgb(142, 171, 190));
        note.setTextSize(10.0f);
        note.setPadding(0, dp(6), 0, dp(6));
        panel.addView(note);
        addPanelButton(panel, "CLOSE", true, () -> closeModal(resumeAfterPanel));
    }

    private interface GarageSelectionHandler { void onSelect(int index); }

    private void addGarageSection(LinearLayout panel, String title) {
        TextView label = new TextView(this);
        label.setText(title);
        label.setTextColor(Color.rgb(113, 215, 232));
        label.setTextSize(11.0f);
        label.setTypeface(Typeface.DEFAULT, Typeface.BOLD);
        LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        params.topMargin = dp(10);
        panel.addView(label, params);
    }

    private void addGarageChoice(LinearLayout panel, String[] names, int[] costs,
                                 int selected, int unlockMask, GarageSelectionHandler handler) {
        for (int i = 0; i < names.length; ++i) {
            final int index = i;
            boolean unlocked = (unlockMask & (1 << i)) != 0;
            String suffix = unlocked ? "  •  SELECT" : "  •  " + costs[i] + " COINS";
            TextView choice = makeMenuButton(
                    (i == selected ? "✓  " : "") + names[i] + suffix, i == selected);
            LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, dp(34));
            params.topMargin = dp(4);
            panel.addView(choice, params);
            choice.setOnClickListener(view -> handler.onSelect(index));
        }
    }

    private void persistGarageState() {
        getPreferences(MODE_PRIVATE).edit()
                .putInt("coin_balance", coinBalance)
                .putInt("garage_paint", selectedPaintIndex)
                .putInt("garage_wheel", selectedWheelIndex)
                .putInt("garage_neon", selectedNeonIndex)
                .putInt("garage_paint_unlocks", paintUnlockMask)
                .putInt("garage_wheel_unlocks", wheelUnlockMask)
                .putInt("garage_neon_unlocks", neonUnlockMask)
                .putInt("garage_engine_level", engineUpgradeLevel)
                .putInt("garage_grip_level", gripUpgradeLevel)
                .apply();
    }

    private void applyGarageCustomization() {
        nativeSetVehicleCustomization(selectedPaintIndex, selectedWheelIndex,
                selectedNeonIndex, engineUpgradeLevel, gripUpgradeLevel);
    }

    private void selectGaragePaint(int index, boolean resumeAfterPanel) {
        if ((paintUnlockMask & (1 << index)) == 0) {
            if (coinBalance < PAINT_COSTS[index]) return;
            coinBalance -= PAINT_COSTS[index];
            paintUnlockMask |= (1 << index);
        }
        selectedPaintIndex = index;
        finishGarageSelection(resumeAfterPanel);
    }

    private void selectGarageWheel(int index, boolean resumeAfterPanel) {
        if ((wheelUnlockMask & (1 << index)) == 0) {
            if (coinBalance < WHEEL_COSTS[index]) return;
            coinBalance -= WHEEL_COSTS[index];
            wheelUnlockMask |= (1 << index);
        }
        selectedWheelIndex = index;
        finishGarageSelection(resumeAfterPanel);
    }

    private void selectGarageNeon(int index, boolean resumeAfterPanel) {
        if ((neonUnlockMask & (1 << index)) == 0) {
            if (coinBalance < NEON_COSTS[index]) return;
            coinBalance -= NEON_COSTS[index];
            neonUnlockMask |= (1 << index);
        }
        selectedNeonIndex = index;
        finishGarageSelection(resumeAfterPanel);
    }

    private void addUpgradeChoice(LinearLayout panel, String title, int level,
                                  boolean resumeAfterPanel, boolean engine) {
        int cost = level >= MAX_UPGRADE_LEVEL ? 0 : 6 + level * 4;
        TextView choice = makeMenuButton(level >= MAX_UPGRADE_LEVEL
                ? title + "  •  MAX"
                : title + "  •  LV " + level + " → " + (level + 1) +
                  "  •  " + cost + " COINS", false);
        LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, dp(38));
        params.topMargin = dp(4);
        panel.addView(choice, params);
        choice.setOnClickListener(view -> {
            if (level >= MAX_UPGRADE_LEVEL || coinBalance < cost) return;
            coinBalance -= cost;
            if (engine) engineUpgradeLevel++; else gripUpgradeLevel++;
            finishGarageSelection(resumeAfterPanel);
        });
    }

    private void finishGarageSelection(boolean resumeAfterPanel) {
        persistGarageState();
        applyGarageCustomization();
        rebuildGaragePanel(resumeAfterPanel);
    }

    private void rebuildGaragePanel(boolean resumeAfterPanel) {
        if (modalOverlay != null && modalOverlay.getParent() instanceof ViewGroup) {
            ((ViewGroup) modalOverlay.getParent()).removeView(modalOverlay);
        }
        modalOverlay = null;
        buildGaragePanel(resumeAfterPanel);
    }

    private void addMissionLine(LinearLayout panel, int bit, String title, String description) {
        boolean complete = (missionMask & bit) != 0;
        TextView line = new TextView(this);
        line.setText((complete ? "✓  " : "○  ") + title + "\n" + description);
        line.setTextColor(complete ? Color.rgb(112, 220, 192) : Color.rgb(220, 235, 246));
        line.setTextSize(12.0f);
        line.setPadding(dp(8), dp(8), dp(8), dp(8));
        line.setBackground(makePanelBackground());
        LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        params.topMargin = dp(7);
        panel.addView(line, params);
    }

    private void closeModal(boolean resumeGame) {
        if (modalOverlay != null && modalOverlay.getParent() instanceof ViewGroup) {
            ((ViewGroup) modalOverlay.getParent()).removeView(modalOverlay);
        }
        modalOverlay = null;
        if (drivingStarted) {
            uiPaused = !resumeGame;
            nativeSetPaused(!resumeGame);
            if (resumeGame) {
                addTouchControls();
                startHudUpdates();
            }
        }
    }

    private void showSettingsPanel() {
        createModalOverlay("SETTINGS");
        LinearLayout panel = modalPanel();
        if (panel == null) return;
        addVolumeSetting(panel, "MUSIC SOUND", musicSoundPercent, true);
        addVolumeSetting(panel, "GAME SOUND", gameSoundPercent, false);
        addShadowQualitySetting(panel);
        addControlModeSetting(panel);

        CheckBox fxaa = new CheckBox(this);
        fxaa.setText("FXAA  •  EDGE SMOOTHING");
        fxaa.setTextColor(Color.rgb(220, 235, 246));
        fxaa.setButtonTintList(ColorStateList.valueOf(Color.rgb(55, 185, 211)));
        fxaa.setChecked(fxaaEnabled);
        LinearLayout.LayoutParams fxaaParams = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, dp(42));
        fxaaParams.topMargin = dp(7);
        panel.addView(fxaa, fxaaParams);
        fxaa.setOnCheckedChangeListener((button, checked) -> {
            fxaaEnabled = checked;
            getPreferences(MODE_PRIVATE).edit().putBoolean("fxaa_enabled", checked).apply();
            nativeSetGraphicsOptions(fxaaEnabled, msaaEnabled);
        });

        CheckBox msaa = new CheckBox(this);
        msaa.setText("MSAA  •  4X WHEN SUPPORTED");
        msaa.setTextColor(Color.rgb(220, 235, 246));
        msaa.setButtonTintList(ColorStateList.valueOf(Color.rgb(55, 185, 211)));
        msaa.setChecked(msaaEnabled);
        panel.addView(msaa, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, dp(42)));
        msaa.setOnCheckedChangeListener((button, checked) -> {
            msaaEnabled = checked;
            getPreferences(MODE_PRIVATE).edit().putBoolean("msaa_enabled", checked).apply();
            nativeSetGraphicsOptions(fxaaEnabled, msaaEnabled);
        });
        CheckBox sgsr = new CheckBox(this);
        sgsr.setText("SNAPDRAGON SGSR REQUEST  •  ON / OFF");
        sgsr.setTextColor(Color.rgb(220, 235, 246));
        sgsr.setButtonTintList(ColorStateList.valueOf(Color.rgb(55, 185, 211)));
        sgsr.setChecked(sgsrEnabled);
        LinearLayout.LayoutParams sgsrParams = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, dp(42));
        sgsrParams.topMargin = dp(7);
        panel.addView(sgsr, sgsrParams);
        sgsr.setOnCheckedChangeListener((button, checked) -> {
            sgsrEnabled = checked;
            getPreferences(MODE_PRIVATE).edit().putBoolean("sgsr_enabled", checked).apply();
            nativeSetVisualOptions(shadowQuality, sgsrEnabled);
        });

        TextView scalerNote = new TextView(this);
        scalerNote.setText("Portable GSR 1.0 runs on PowerVR. Qualcomm's proprietary SGSR runtime is not linked in this build.");
        scalerNote.setTextColor(Color.rgb(142, 171, 190));
        scalerNote.setTextSize(10.0f);
        scalerNote.setPadding(dp(4), dp(2), dp(4), dp(5));
        panel.addView(scalerNote, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        addPanelButton(panel, "BACK", true, this::showPauseMenu);
    }

    private void addControlModeSetting(LinearLayout panel) {
        TextView label = new TextView(this);
        label.setText("DRIVING CONTROL");
        label.setTextColor(Color.rgb(217, 234, 246));
        label.setTextSize(12.0f);
        label.setTypeface(Typeface.DEFAULT, Typeface.BOLD);
        LinearLayout.LayoutParams labelParams = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        labelParams.topMargin = dp(13);
        panel.addView(label, labelParams);

        LinearLayout choices = new LinearLayout(this);
        choices.setOrientation(LinearLayout.HORIZONTAL);
        LinearLayout.LayoutParams rowParams = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, dp(40));
        rowParams.topMargin = dp(5);
        panel.addView(choices, rowParams);
        String[] names = {"BUTTON MODE", "ANALOG MODE"};
        for (int mode = 0; mode < names.length; ++mode) {
            final int value = mode;
            TextView option = makeMenuButton(names[mode], controlMode == mode);
            option.setTextSize(10.0f);
            LinearLayout.LayoutParams optionParams = new LinearLayout.LayoutParams(
                    0, ViewGroup.LayoutParams.MATCH_PARENT, 1.0f);
            optionParams.setMargins(dp(2), 0, dp(2), 0);
            choices.addView(option, optionParams);
            option.setOnClickListener(view -> {
                controlMode = value;
                getPreferences(MODE_PRIVATE).edit()
                        .putInt("control_mode", controlMode).apply();
                leftPressed = rightPressed = false;
                analogSteering = 0.0f;
                sendControlState();
                showSettingsPanel();
            });
        }
        TextView hint = new TextView(this);
        hint.setText(controlMode == 0
                ? "Tap and hold left/right arrows to steer."
                : "Drag the left stick sideways to steer; gas and brake stay on the right.");
        hint.setTextColor(Color.rgb(142, 171, 190));
        hint.setTextSize(10.0f);
        LinearLayout.LayoutParams hintParams = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        hintParams.topMargin = dp(3);
        panel.addView(hint, hintParams);
    }

    private void addShadowQualitySetting(LinearLayout panel) {
        TextView label = new TextView(this);
        label.setText("SHADOW QUALITY");
        label.setTextColor(Color.rgb(217, 234, 246));
        label.setTextSize(12.0f);
        label.setTypeface(Typeface.DEFAULT, Typeface.BOLD);
        LinearLayout.LayoutParams labelParams = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        labelParams.topMargin = dp(13);
        panel.addView(label, labelParams);

        LinearLayout choices = new LinearLayout(this);
        choices.setOrientation(LinearLayout.HORIZONTAL);
        LinearLayout.LayoutParams choicesParams = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, dp(38));
        choicesParams.topMargin = dp(5);
        panel.addView(choices, choicesParams);
        String[] names = {"LOW", "MEDIUM", "HIGH"};
        for (int quality = 0; quality < names.length; ++quality) {
            final int value = quality;
            TextView option = makeMenuButton(names[quality], quality == shadowQuality);
            option.setTextSize(10.0f);
            LinearLayout.LayoutParams optionParams = new LinearLayout.LayoutParams(
                    0, ViewGroup.LayoutParams.MATCH_PARENT, 1.0f);
            optionParams.setMargins(dp(2), 0, dp(2), 0);
            choices.addView(option, optionParams);
            option.setOnClickListener(view -> {
                shadowQuality = value;
                getPreferences(MODE_PRIVATE).edit()
                        .putInt("shadow_quality", shadowQuality).apply();
                nativeSetVisualOptions(shadowQuality, sgsrEnabled);
                showSettingsPanel();
            });
        }
    }

    private void addVolumeSetting(LinearLayout panel, String title, int initial,
                                  boolean music) {
        TextView label = new TextView(this);
        label.setText(title + "  " + initial + "%");
        label.setTextColor(Color.rgb(217, 234, 246));
        label.setTextSize(12.0f);
        label.setTypeface(Typeface.DEFAULT, Typeface.BOLD);
        LinearLayout.LayoutParams labelParams = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        labelParams.topMargin = dp(13);
        panel.addView(label, labelParams);

        SeekBar slider = new SeekBar(this);
        slider.setMax(100);
        slider.setProgress(initial);
        slider.setProgressTintList(ColorStateList.valueOf(Color.rgb(30, 168, 198)));
        slider.setThumbTintList(ColorStateList.valueOf(Color.rgb(130, 224, 237)));
        panel.addView(slider, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, dp(34)));
        slider.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar seekBar, int progress, boolean fromUser) {
                label.setText(title + "  " + progress + "%");
                if (music) musicSoundPercent = progress;
                else gameSoundPercent = progress;
                getPreferences(MODE_PRIVATE).edit()
                        .putInt(music ? "music_volume" : "game_volume", progress).apply();
                nativeSetAudioVolumes(musicSoundPercent / 100.0f, gameSoundPercent / 100.0f);
            }
            @Override public void onStartTrackingTouch(SeekBar seekBar) { }
            @Override public void onStopTrackingTouch(SeekBar seekBar) { }
        });
    }

    private void addTouchControls() {
        ViewGroup root = decorGroup();
        if (!(root instanceof FrameLayout)) return;
        FrameLayout decor = (FrameLayout) root;

        if (controlOverlay != null && controlOverlay.getParent() instanceof ViewGroup) {
            ((ViewGroup) controlOverlay.getParent()).removeView(controlOverlay);
        }
        controlOverlay = new FrameLayout(this);
        controlOverlay.setClipChildren(false);
        controlOverlay.setClipToPadding(false);
        decor.addView(controlOverlay, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        if (controlMode == 0) {
            addTouchButton(controlOverlay, "", "Steer left",
                    "direction_left.png", Gravity.BOTTOM | Gravity.START,
                    14, 0, 0, 18, () -> leftPressed = true, () -> leftPressed = false);
            addTouchButton(controlOverlay, "", "Steer right",
                    "direction_right.png", Gravity.BOTTOM | Gravity.START,
                    106, 0, 0, 18, () -> rightPressed = true, () -> rightPressed = false);
        } else {
            addAnalogStick(controlOverlay);
        }

        addTouchButton(controlOverlay, "GAS", "Accelerate",
                "button_circle.png", Gravity.BOTTOM | Gravity.END,
                0, 0, 14, 18, () -> throttlePressed = true, () -> throttlePressed = false);
        addTouchButton(controlOverlay, "REV", "Reverse gear",
                "button_square.png", Gravity.BOTTOM | Gravity.END,
                0, 0, 106, 18, () -> reversePressed = true, () -> reversePressed = false);
        addTouchButton(controlOverlay, "BRAKE", "Brake and drift",
                "button_hexagon.png", Gravity.BOTTOM | Gravity.END,
                0, 0, 60, 108, () -> driftPressed = true, () -> driftPressed = false);
    }

    private void addAnalogStick(FrameLayout overlay) {
        AnalogStickView stick = new AnalogStickView();
        FrameLayout.LayoutParams params = new FrameLayout.LayoutParams(
                dp(150), dp(150), Gravity.BOTTOM | Gravity.START);
        params.setMargins(dp(12), 0, 0, dp(10));
        overlay.addView(stick, params);
    }

    private final class AnalogStickView extends View {
        private final Paint basePaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint ringPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint knobPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint highlightPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private float axisX;
        private float axisY;
        private int activePointerId = -1;

        AnalogStickView() {
            super(MainActivity.this);
            setContentDescription("Analog steering stick");
            setClickable(true);
            basePaint.setColor(Color.argb(96, 7, 17, 38));
            ringPaint.setColor(Color.argb(190, 104, 194, 255));
            ringPaint.setStyle(Paint.Style.STROKE);
            ringPaint.setStrokeWidth(dp(2));
            knobPaint.setColor(Color.argb(192, 31, 143, 184));
            highlightPaint.setColor(Color.argb(170, 225, 246, 255));
        }

        @Override
        protected void onDraw(Canvas canvas) {
            super.onDraw(canvas);
            float cx = getWidth() * 0.5f;
            float cy = getHeight() * 0.5f;
            float radius = Math.min(getWidth(), getHeight()) * 0.42f;
            canvas.drawCircle(cx, cy, radius, basePaint);
            canvas.drawCircle(cx, cy, radius, ringPaint);
            canvas.drawCircle(cx, cy, radius * 0.66f, ringPaint);
            float knobX = cx + axisX * radius * 0.56f;
            float knobY = cy + axisY * radius * 0.56f;
            canvas.drawCircle(knobX, knobY, radius * 0.34f, knobPaint);
            canvas.drawCircle(knobX - radius * 0.07f, knobY - radius * 0.08f,
                    radius * 0.18f, highlightPaint);
        }

        private void updateStickFromPointer(MotionEvent event, int pointerIndex) {
            float cx = getWidth() * 0.5f;
            float cy = getHeight() * 0.5f;
            float radius = Math.max(1.0f, Math.min(getWidth(), getHeight()) * 0.42f);
            float dx = event.getX(pointerIndex) - cx;
            float dy = event.getY(pointerIndex) - cy;
            float length = (float) Math.sqrt(dx * dx + dy * dy);
            if (length > radius) {
                dx *= radius / length;
                dy *= radius / length;
            }
            axisX = dx / radius;
            axisY = dy / radius;
            float amount = Math.abs(axisX);
            analogSteering = amount < 0.08f ? 0.0f
                    : Math.signum(axisX) * Math.min(1.0f, (amount - 0.08f) / 0.92f);
            sendControlState();
            invalidate();
        }

        private void releaseStick() {
            activePointerId = -1;
            axisX = axisY = analogSteering = 0.0f;
            sendControlState();
            invalidate();
        }

        @Override
        public boolean onTouchEvent(MotionEvent event) {
            switch (event.getActionMasked()) {
                case MotionEvent.ACTION_DOWN:
                    activePointerId = event.getPointerId(event.getActionIndex());
                    updateStickFromPointer(event, event.getActionIndex());
                    return true;
                case MotionEvent.ACTION_POINTER_DOWN:
                    // Do not let gas/brake fingers steal the active steering pointer.
                    return true;
                case MotionEvent.ACTION_MOVE: {
                    if (activePointerId < 0) return true;
                    int index = event.findPointerIndex(activePointerId);
                    if (index >= 0) updateStickFromPointer(event, index);
                    return true;
                }
                case MotionEvent.ACTION_POINTER_UP:
                    if (event.getPointerId(event.getActionIndex()) == activePointerId) {
                        releaseStick();
                    }
                    return true;
                case MotionEvent.ACTION_UP:
                case MotionEvent.ACTION_CANCEL:
                    releaseStick();
                    return true;
                default:
                    return true;
            }
        }
    }

    private TextView makeMenuButton(String label, boolean primary) {
        TextView button = new TextView(this);
        button.setText(label);
        button.setTextColor(Color.rgb(232, 244, 252));
        button.setTextSize(14.0f);
        button.setTypeface(Typeface.DEFAULT, Typeface.BOLD);
        button.setGravity(Gravity.CENTER);
        button.setPadding(dp(14), dp(8), dp(14), dp(8));
        button.setClickable(true);
        button.setFocusable(true);
        GradientDrawable background = new GradientDrawable();
        background.setCornerRadius(dp(7));
        background.setColor(primary ? Color.rgb(20, 126, 164) : Color.rgb(29, 43, 59));
        background.setStroke(dp(1), primary
                ? Color.rgb(31, 164, 194) : Color.rgb(57, 82, 104));
        button.setBackground(background);
        return button;
    }

    private void addMainMenu() {
        ViewGroup root = decorGroup();
        if (!(root instanceof FrameLayout)) return;
        FrameLayout decor = (FrameLayout) root;

        menuOverlay = new FrameLayout(this);
        menuOverlay.setBackgroundColor(Color.rgb(9, 15, 25));
        menuOverlay.setClickable(true);

        LinearLayout panel = new LinearLayout(this);
        panel.setOrientation(LinearLayout.VERTICAL);
        panel.setGravity(Gravity.CENTER_HORIZONTAL);
        panel.setPadding(dp(22), dp(12), dp(22), dp(12));
        GradientDrawable panelBackground = new GradientDrawable();
        panelBackground.setColor(Color.rgb(18, 29, 44));
        panelBackground.setCornerRadius(dp(8));
        panelBackground.setStroke(dp(1), Color.rgb(49, 79, 103));
        panel.setBackground(panelBackground);
        panel.setElevation(dp(10));

        TextView title = new TextView(this);
        title.setText("NEONDRIFT");
        title.setTextColor(Color.rgb(235, 245, 255));
        title.setTextSize(26.0f);
        title.setTypeface(Typeface.DEFAULT, Typeface.BOLD);
        title.setGravity(Gravity.CENTER);
        panel.addView(title, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        TextView subtitle = new TextView(this);
        subtitle.setText("2.5D CITY DRIFT  •  MOBILE PROTOTYPE");
        subtitle.setTextColor(Color.rgb(112, 171, 202));
        subtitle.setTextSize(10.0f);
        subtitle.setGravity(Gravity.CENTER);
        LinearLayout.LayoutParams subtitleLayout = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        subtitleLayout.topMargin = dp(3);
        panel.addView(subtitle, subtitleLayout);

        menuSelectedVehicle = new TextView(this);
        menuSelectedVehicle.setText(VEHICLE_LABELS[selectedCarIndex]);
        menuSelectedVehicle.setTextColor(Color.rgb(220, 236, 247));
        menuSelectedVehicle.setTextSize(15.0f);
        menuSelectedVehicle.setTypeface(Typeface.DEFAULT, Typeface.BOLD);
        menuSelectedVehicle.setGravity(Gravity.CENTER);
        LinearLayout.LayoutParams selectedLayout = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        selectedLayout.topMargin = dp(10);
        panel.addView(menuSelectedVehicle, selectedLayout);

        TextView choose = makeMenuButton("PILIH KENDARAAN", false);
        LinearLayout.LayoutParams chooseLayout = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, dp(38));
        chooseLayout.topMargin = dp(6);
        panel.addView(choose, chooseLayout);
        choose.setOnClickListener(view -> showVehiclePicker());

        menuSelectedMap = new TextView(this);
        menuSelectedMap.setText(MAP_LABELS[selectedMapIndex]);
        menuSelectedMap.setTextColor(Color.rgb(112, 205, 221));
        menuSelectedMap.setTextSize(11.0f);
        menuSelectedMap.setTypeface(Typeface.DEFAULT, Typeface.BOLD);
        menuSelectedMap.setGravity(Gravity.CENTER);
        LinearLayout.LayoutParams mapLabelLayout = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        mapLabelLayout.topMargin = dp(12);
        panel.addView(menuSelectedMap, mapLabelLayout);

        TextView chooseMap = makeMenuButton("PILIH MAP", false);
        LinearLayout.LayoutParams chooseMapLayout = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, dp(38));
        chooseMapLayout.topMargin = dp(4);
        panel.addView(chooseMap, chooseMapLayout);
        chooseMap.setOnClickListener(view -> showMapPicker());

        menuSelectedMode = new TextView(this);
        menuSelectedMode.setText(DRIVE_MODE_LABELS[selectedDriveMode]);
        menuSelectedMode.setTextColor(Color.rgb(112, 205, 221));
        menuSelectedMode.setTextSize(11.0f);
        menuSelectedMode.setTypeface(Typeface.DEFAULT, Typeface.BOLD);
        menuSelectedMode.setGravity(Gravity.CENTER);
        LinearLayout.LayoutParams modeLabelLayout = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        modeLabelLayout.topMargin = dp(8);
        panel.addView(menuSelectedMode, modeLabelLayout);

        TextView chooseMode = makeMenuButton("PILIH MODE", false);
        LinearLayout.LayoutParams chooseModeLayout = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, dp(34));
        chooseModeLayout.topMargin = dp(3);
        panel.addView(chooseMode, chooseModeLayout);
        chooseMode.setOnClickListener(view -> showDriveModePicker());

        menuMissionStatus = makeMenuButton(missionButtonLabel(), false);
        LinearLayout.LayoutParams missionLayout = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, dp(34));
        missionLayout.topMargin = dp(5);
        panel.addView(menuMissionStatus, missionLayout);
        menuMissionStatus.setOnClickListener(view -> showMissionsPanel());

        TextView garageButton = makeMenuButton("NEON GARAGE  •  " + coinBalance + " COINS", false);
        LinearLayout.LayoutParams garageLayout = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, dp(36));
        garageLayout.topMargin = dp(5);
        panel.addView(garageButton, garageLayout);
        garageButton.setOnClickListener(view -> showGaragePanel());

        TextView start = makeMenuButton("MULAI BERKENDARA", true);
        LinearLayout.LayoutParams startLayout = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, dp(42));
        startLayout.topMargin = dp(6);
        panel.addView(start, startLayout);
        start.setOnClickListener(view -> startDriving());

        ScrollView menuScroll = new ScrollView(this);
        menuScroll.setFillViewport(false);
        menuScroll.setVerticalScrollBarEnabled(false);
        menuScroll.addView(panel);
        FrameLayout.LayoutParams panelLayout = new FrameLayout.LayoutParams(
                dp(380), ViewGroup.LayoutParams.MATCH_PARENT, Gravity.CENTER);
        panelLayout.setMargins(dp(18), dp(10), dp(18), dp(10));
        menuOverlay.addView(menuScroll, panelLayout);
        decor.addView(menuOverlay, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
    }

    private void showVehiclePicker() {
        stopHudUpdates();
        final boolean resumeAfterPicker = drivingStarted && !uiPaused;
        if (drivingStarted) nativeSetPaused(true);
        createModalOverlay("SELECT VEHICLE");
        LinearLayout panel = modalPanel();
        if (panel == null) return;
        ScrollView scroll = new ScrollView(this);
        LinearLayout choices = new LinearLayout(this);
        choices.setOrientation(LinearLayout.VERTICAL);
        scroll.addView(choices);
        scroll.setFillViewport(false);
        scroll.setVerticalScrollBarEnabled(true);
        scroll.setScrollbarFadingEnabled(false);
        scroll.setNestedScrollingEnabled(true);
        // Keep swipes with the nested vehicle list instead of the modal parent.
        scroll.setOnTouchListener((view, event) -> {
            final int action = event.getActionMasked();
            if (action == MotionEvent.ACTION_DOWN || action == MotionEvent.ACTION_MOVE) {
                view.getParent().requestDisallowInterceptTouchEvent(true);
            } else if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_CANCEL) {
                view.getParent().requestDisallowInterceptTouchEvent(false);
            }
            return false;
        });
        LinearLayout.LayoutParams scrollParams = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, dp(250));
        scrollParams.topMargin = dp(10);
        panel.addView(scroll, scrollParams);
        for (int i = 0; i < VEHICLE_LABELS.length; ++i) {
            final int index = i;
            TextView choice = new TextView(this);
            choice.setText((i == selectedCarIndex ? "●  " : "○  ") + VEHICLE_LABELS[i]);
            choice.setTextColor(i == selectedCarIndex
                    ? Color.rgb(107, 220, 237) : Color.rgb(220, 235, 246));
            choice.setTextSize(13.0f);
            choice.setGravity(Gravity.CENTER_VERTICAL);
            choice.setPadding(dp(10), dp(8), dp(10), dp(8));
            choices.addView(choice, new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, dp(34)));
            choice.setOnClickListener(view -> {
                selectedCarIndex = index;
                nativeSelectCar(index);
                getPreferences(MODE_PRIVATE).edit().putInt("selected_vehicle", index).apply();
                if (menuSelectedVehicle != null) menuSelectedVehicle.setText(VEHICLE_LABELS[index]);
                closeModal(false);
                if (resumeAfterPicker) {
                    uiPaused = false;
                    nativeSetPaused(false);
                    startHudUpdates();
                } else if (drivingStarted) {
                    uiPaused = true;
                    nativeSetPaused(true);
                }
            });
        }
        addPanelButton(panel, "CLOSE", false, () -> {
            closeModal(false);
            if (resumeAfterPicker) {
                uiPaused = false;
                nativeSetPaused(false);
                startHudUpdates();
            } else if (drivingStarted) {
                uiPaused = true;
                nativeSetPaused(true);
            }
        });
    }

    private void showMapPicker() {
        stopHudUpdates();
        final boolean resumeAfterPicker = drivingStarted && !uiPaused;
        if (drivingStarted) nativeSetPaused(true);
        createModalOverlay("SELECT MAP");
        LinearLayout panel = modalPanel();
        if (panel == null) return;
        for (int i = 0; i < MAP_LABELS.length; ++i) {
            final int index = i;
            TextView choice = makeMenuButton(
                    (i == selectedMapIndex ? "●  " : "○  ") + MAP_LABELS[i],
                    i == selectedMapIndex);
            LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, dp(42));
            params.topMargin = dp(7);
            panel.addView(choice, params);
            choice.setOnClickListener(view -> {
                selectedMapIndex = index;
                nativeSelectMap(index);
                getPreferences(MODE_PRIVATE).edit().putInt("selected_map", index).apply();
                if (menuSelectedMap != null) menuSelectedMap.setText(MAP_LABELS[index]);
                closeModal(false);
                if (resumeAfterPicker) {
                    uiPaused = false;
                    nativeSetPaused(false);
                    startHudUpdates();
                } else if (drivingStarted) {
                    uiPaused = true;
                    nativeSetPaused(true);
                }
            });
        }
        addPanelButton(panel, "CLOSE", false, () -> {
            closeModal(false);
            if (resumeAfterPicker) {
                uiPaused = false;
                nativeSetPaused(false);
                startHudUpdates();
            } else if (drivingStarted) {
                uiPaused = true;
                nativeSetPaused(true);
            }
        });
    }

    private void showDriveModePicker() {
        stopHudUpdates();
        final boolean resumeAfterPicker = drivingStarted && !uiPaused;
        if (drivingStarted) nativeSetPaused(true);
        createModalOverlay("SELECT DRIVE MODE");
        LinearLayout panel = modalPanel();
        if (panel == null) return;
        for (int i = 0; i < DRIVE_MODE_LABELS.length; ++i) {
            final int index = i;
            TextView choice = makeMenuButton(
                    (i == selectedDriveMode ? "●  " : "○  ") + DRIVE_MODE_LABELS[i],
                    i == selectedDriveMode);
            LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, dp(42));
            params.topMargin = dp(7);
            panel.addView(choice, params);
            choice.setOnClickListener(view -> {
                selectedDriveMode = index;
                coinsAwardedThisRun = 0;
                nativeSelectDriveMode(index);
                getPreferences(MODE_PRIVATE).edit()
                        .putInt("drive_mode", index).apply();
                if (menuSelectedMode != null)
                    menuSelectedMode.setText(DRIVE_MODE_LABELS[index]);
                closeModal(false);
                if (resumeAfterPicker) {
                    uiPaused = false;
                    nativeSetPaused(false);
                    startHudUpdates();
                } else if (drivingStarted) {
                    uiPaused = true;
                    nativeSetPaused(true);
                }
            });
        }
        addPanelButton(panel, "CLOSE", false, () -> {
            closeModal(false);
            if (resumeAfterPicker) {
                uiPaused = false;
                nativeSetPaused(false);
                startHudUpdates();
            } else if (drivingStarted) {
                uiPaused = true;
                nativeSetPaused(true);
            }
        });
    }

    private void startDriving() {
        if (drivingStarted) return;
        drivingStarted = true;
        if (menuOverlay != null) {
            ViewGroup parent = (ViewGroup) menuOverlay.getParent();
            if (parent != null) parent.removeView(menuOverlay);
            menuOverlay = null;
        }
        uiPaused = false;
        coinsAwardedThisRun = 0;
        nativeSetPaused(false);
        addCameraDragArea();
        addTouchControls();
        addDriveHud();
    }

    private void addDriveHud() {
        ViewGroup root = decorGroup();
        if (!(root instanceof FrameLayout)) return;
        FrameLayout decor = (FrameLayout) root;
        TextView vehicleButton = makeMenuButton("CAR  ▾", false);
        vehicleButton.setTextSize(11.0f);
        FrameLayout.LayoutParams vehicleLayout = new FrameLayout.LayoutParams(
                dp(112), dp(38), Gravity.TOP | Gravity.START);
        vehicleLayout.setMargins(dp(14), dp(12), 0, 0);
        decor.addView(vehicleButton, vehicleLayout);
        vehicleButton.setOnClickListener(view -> showVehiclePicker());

        TextView mapButton = makeMenuButton("MAP  ▾", false);
        mapButton.setTextSize(11.0f);
        FrameLayout.LayoutParams mapLayout = new FrameLayout.LayoutParams(
                dp(112), dp(34), Gravity.TOP | Gravity.START);
        mapLayout.setMargins(dp(14), dp(54), 0, 0);
        decor.addView(mapButton, mapLayout);
        mapButton.setOnClickListener(view -> showMapPicker());

        TextView modeButton = makeMenuButton("MODE  ▾", false);
        modeButton.setTextSize(11.0f);
        FrameLayout.LayoutParams modeLayout = new FrameLayout.LayoutParams(
                dp(112), dp(34), Gravity.TOP | Gravity.START);
        modeLayout.setMargins(dp(14), dp(94), 0, 0);
        decor.addView(modeButton, modeLayout);
        modeButton.setOnClickListener(view -> showDriveModePicker());

        TextView missionButton = makeMenuButton(missionButtonLabel(), false);
        missionButton.setTextSize(10.0f);
        FrameLayout.LayoutParams missionLayout = new FrameLayout.LayoutParams(
                dp(124), dp(32), Gravity.TOP | Gravity.START);
        missionLayout.setMargins(dp(14), dp(132), 0, 0);
        decor.addView(missionButton, missionLayout);
        missionButton.setOnClickListener(view -> showMissionsPanel());

        TextView garageButton = makeMenuButton("GARAGE", false);
        garageButton.setTextSize(10.0f);
        FrameLayout.LayoutParams garageLayout = new FrameLayout.LayoutParams(
                dp(112), dp(30), Gravity.TOP | Gravity.START);
        garageLayout.setMargins(dp(14), dp(168), 0, 0);
        decor.addView(garageButton, garageLayout);
        garageButton.setOnClickListener(view -> showGaragePanel());

        hudStats = new TextView(this);
        hudStats.setTextColor(Color.rgb(180, 229, 243));
        hudStats.setTextSize(10.0f);
        hudStats.setTypeface(Typeface.MONOSPACE, Typeface.BOLD);
        hudStats.setGravity(Gravity.END);
        hudStats.setShadowLayer(dp(2), 0.0f, 0.0f, Color.BLACK);
        FrameLayout.LayoutParams statsLayout = new FrameLayout.LayoutParams(
                dp(248), dp(82), Gravity.TOP | Gravity.END);
        statsLayout.setMargins(0, dp(56), dp(14), 0);
        decor.addView(hudStats, statsLayout);
        refreshDriveHud();
        startHudUpdates();

        TextView pauseButton = makeMenuButton("Ⅱ  PAUSE", true);
        pauseButton.setTextSize(11.0f);
        FrameLayout.LayoutParams pauseLayout = new FrameLayout.LayoutParams(
                dp(104), dp(38), Gravity.TOP | Gravity.END);
        pauseLayout.setMargins(0, dp(12), dp(14), 0);
        decor.addView(pauseButton, pauseLayout);
        pauseButton.setOnClickListener(view -> showPauseMenu());
    }

}
