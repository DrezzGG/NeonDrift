package com.drezz.neondrift;

import android.app.AlertDialog;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.BitmapDrawable;
import android.graphics.drawable.GradientDrawable;
import android.content.res.ColorStateList;
import android.os.Bundle;
import android.text.method.LinkMovementMethod;
import android.text.util.Linkify;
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

    private boolean nativeLibraryLoaded;
    private boolean drivingStarted;
    private int selectedCarIndex = 5;
    private FrameLayout menuOverlay;
    private FrameLayout modalOverlay;
    private TextView menuSelectedVehicle;
    private boolean uiPaused;
    private boolean fxaaEnabled = true;
    private boolean msaaEnabled;
    private int shadowQuality = 1;
    private boolean sgsrEnabled;
    private int musicSoundPercent = 72;
    private int gameSoundPercent = 88;
    private float cameraOffsetX;
    private float cameraOffsetZ;
    private float cameraLastX;
    private float cameraLastY;
    private boolean leftPressed;
    private boolean rightPressed;
    private boolean throttlePressed;
    private boolean brakePressed;
    private boolean handbrakePressed;

    private static native void nativeSetControls(
            float throttle, float brake, float steering, float handbrake);
    private static native void nativeSetCrashStagePath(String path);
    private static native void nativeSelectCar(int index);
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
            musicSoundPercent = getPreferences(MODE_PRIVATE).getInt("music_volume", 72);
            gameSoundPercent = getPreferences(MODE_PRIVATE).getInt("game_volume", 88);
            fxaaEnabled = getPreferences(MODE_PRIVATE).getBoolean("fxaa_enabled", true);
            msaaEnabled = getPreferences(MODE_PRIVATE).getBoolean("msaa_enabled", false);
            shadowQuality = getPreferences(MODE_PRIVATE).getInt("shadow_quality", 1);
            shadowQuality = Math.max(0, Math.min(2, shadowQuality));
            sgsrEnabled = getPreferences(MODE_PRIVATE).getBoolean("sgsr_enabled", false);
            nativeSetAudioVolumes(musicSoundPercent / 100.0f, gameSoundPercent / 100.0f);
            nativeSetGraphicsOptions(fxaaEnabled, msaaEnabled);
            nativeSetVisualOptions(shadowQuality, sgsrEnabled);
        } catch (LinkageError error) {
            CrashDiagnostics.writeStage(this, "java: native library load or JNI setup failed");
            throw error;
        }
        CrashDiagnostics.writeStage(this, "java: native library loaded; before GameActivity super.onCreate");
        super.onCreate(savedInstanceState);
        CrashDiagnostics.writeStage(this, "java: GameActivity super.onCreate completed");
        addMainMenu();
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (nativeLibraryLoaded && !uiPaused) nativeSetPaused(false);
        CrashDiagnostics.writeStage(this, "java: Activity resumed");
    }

    @Override
    protected void onPause() {
        leftPressed = rightPressed = throttlePressed = false;
        brakePressed = handbrakePressed = false;
        sendControlState();
        if (nativeLibraryLoaded) nativeSetPaused(true);
        super.onPause();
        CrashDiagnostics.writeStage(this, "java: Activity paused");
    }

    @Override
    protected void onDestroy() {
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
        float steering = (rightPressed ? 1.0f : 0.0f) - (leftPressed ? 1.0f : 0.0f);
        nativeSetControls(throttlePressed ? 1.0f : 0.0f,
                brakePressed ? 1.0f : 0.0f, steering,
                handbrakePressed ? 1.0f : 0.0f);
    }

    private TextView makeControl(String label, String description, String spriteFile) {
        TextView button = new TextView(this);
        button.setText(label);
        button.setTextColor(Color.WHITE);
        button.setTextSize(12.0f);
        button.setTypeface(Typeface.DEFAULT, Typeface.BOLD);
        button.setGravity(Gravity.CENTER);
        button.setPadding(dp(5), dp(5), dp(5), dp(5));
        button.setContentDescription(description);
        button.setClickable(true);
        button.setFocusable(true);
        button.setElevation(dp(7));

        boolean spriteLoaded = false;
        if (spriteFile != null) {
            String spritePath = "ui/mobile_controls/Sprites/Style F/Default/" + spriteFile;
            try (InputStream input = getAssets().open(spritePath)) {
                Bitmap bitmap = BitmapFactory.decodeStream(input);
                if (bitmap != null) {
                    int iconSize = dp(48);
                    Bitmap scaled = Bitmap.createScaledBitmap(
                            bitmap, iconSize, iconSize, true);
                    if (scaled != bitmap) bitmap.recycle();
                    BitmapDrawable icon = new BitmapDrawable(getResources(), scaled);
                    icon.setFilterBitmap(true);
                    button.setCompoundDrawablesWithIntrinsicBounds(null, icon, null, null);
                    button.setCompoundDrawablePadding(dp(1));
                    button.setTextSize(9.0f);
                    button.setBackgroundColor(Color.TRANSPARENT);
                    spriteLoaded = true;
                }
            } catch (Exception ignored) {
                // Keep the labeled fallback control if the source sprite is unavailable.
            }
        }

        if (!spriteLoaded) {
            GradientDrawable background = new GradientDrawable();
            background.setShape(GradientDrawable.OVAL);
            background.setColor(Color.argb(150, 7, 17, 38));
            background.setStroke(dp(2), Color.argb(220, 104, 194, 255));
            button.setBackground(background);
        }
        return button;
    }

    private void addTouchButton(FrameLayout decor, String label, String description,
                                String spriteFile, int gravity, int left, int top,
                                int right, int bottom, Runnable setPressed,
                                Runnable clearPressed) {
        TextView button = makeControl(label, description, spriteFile);
        FrameLayout.LayoutParams layout = new FrameLayout.LayoutParams(dp(72), dp(72), gravity);
        layout.setMargins(dp(left), dp(top), dp(right), dp(bottom));
        decor.addView(button, layout);
        button.setOnTouchListener((view, event) -> {
            switch (event.getActionMasked()) {
                case MotionEvent.ACTION_DOWN:
                case MotionEvent.ACTION_POINTER_DOWN:
                    setPressed.run();
                    sendControlState();
                    view.setAlpha(1.0f);
                    return true;
                case MotionEvent.ACTION_UP:
                case MotionEvent.ACTION_POINTER_UP:
                case MotionEvent.ACTION_CANCEL:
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
                    cameraOffsetX = Math.max(-10.0f, Math.min(10.0f, cameraOffsetX - dx * 0.025f));
                    cameraOffsetZ = Math.max(-10.0f, Math.min(10.0f, cameraOffsetZ + dy * 0.025f));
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
        uiPaused = true;
        leftPressed = rightPressed = throttlePressed = false;
        brakePressed = handbrakePressed = false;
        sendControlState();
        nativeSetPaused(true);
        createModalOverlay("PAUSED");
        LinearLayout panel = modalPanel();
        if (panel == null) return;
        addPanelButton(panel, "RESUME", true, () -> closeModal(true));
        addPanelButton(panel, "SETTINGS", false, this::showSettingsPanel);
        addPanelButton(panel, "CLOSE", false, () -> closeModal(true));
    }

    private void closeModal(boolean resumeGame) {
        if (modalOverlay != null && modalOverlay.getParent() instanceof ViewGroup) {
            ((ViewGroup) modalOverlay.getParent()).removeView(modalOverlay);
        }
        modalOverlay = null;
        if (drivingStarted) {
            uiPaused = !resumeGame;
            nativeSetPaused(!resumeGame);
        }
    }

    private void showSettingsPanel() {
        createModalOverlay("SETTINGS");
        LinearLayout panel = modalPanel();
        if (panel == null) return;
        addVolumeSetting(panel, "MUSIC SOUND", musicSoundPercent, true);
        addVolumeSetting(panel, "GAME SOUND", gameSoundPercent, false);
        addShadowQualitySetting(panel);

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

        addTouchButton(decor, "◀", "Steer left",
                "direction_left.png", Gravity.BOTTOM | Gravity.START,
                22, 0, 0, 24, () -> leftPressed = true, () -> leftPressed = false);
        addTouchButton(decor, "▶", "Steer right",
                "direction_right.png", Gravity.BOTTOM | Gravity.START,
                102, 0, 0, 24, () -> rightPressed = true, () -> rightPressed = false);
        addTouchButton(decor, "GAS", "Accelerate",
                "button_circle.png", Gravity.BOTTOM | Gravity.END,
                0, 0, 22, 24, () -> throttlePressed = true, () -> throttlePressed = false);
        addTouchButton(decor, "BRK", "Brake",
                "button_square.png", Gravity.BOTTOM | Gravity.END,
                0, 0, 102, 24, () -> brakePressed = true, () -> brakePressed = false);
        addTouchButton(decor, "DRIFT", "Handbrake and drift",
                "button_hexagon.png", Gravity.BOTTOM | Gravity.END,
                0, 0, 62, 106, () -> handbrakePressed = true, () -> handbrakePressed = false);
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

        TextView start = makeMenuButton("MULAI BERKENDARA", true);
        LinearLayout.LayoutParams startLayout = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, dp(42));
        startLayout.topMargin = dp(6);
        panel.addView(start, startLayout);
        start.setOnClickListener(view -> startDriving());

        TextView credits = new TextView(this);
        credits.setText("CREDITS  •  BUILD 0.1");
        credits.setTextColor(Color.rgb(128, 141, 158));
        credits.setTextSize(10.0f);
        credits.setGravity(Gravity.CENTER);
        LinearLayout.LayoutParams creditsLayout = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, dp(22));
        creditsLayout.topMargin = dp(0);
        panel.addView(credits, creditsLayout);
        credits.setOnClickListener(view -> showCredits());

        FrameLayout.LayoutParams panelLayout = new FrameLayout.LayoutParams(
                dp(380), ViewGroup.LayoutParams.WRAP_CONTENT, Gravity.CENTER);
        panelLayout.setMargins(dp(18), dp(14), dp(18), dp(14));
        menuOverlay.addView(panel, panelLayout);
        decor.addView(menuOverlay, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
    }

    private void showVehiclePicker() {
        final boolean resumeAfterPicker = drivingStarted && !uiPaused;
        if (drivingStarted) nativeSetPaused(true);
        createModalOverlay("SELECT VEHICLE");
        LinearLayout panel = modalPanel();
        if (panel == null) return;
        ScrollView scroll = new ScrollView(this);
        LinearLayout choices = new LinearLayout(this);
        choices.setOrientation(LinearLayout.VERTICAL);
        scroll.addView(choices);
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
        nativeSetPaused(false);
        addCameraDragArea();
        addTouchControls();
        addDriveHud();
        addCreditsEntry();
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

        TextView pauseButton = makeMenuButton("Ⅱ  PAUSE", true);
        pauseButton.setTextSize(11.0f);
        FrameLayout.LayoutParams pauseLayout = new FrameLayout.LayoutParams(
                dp(104), dp(38), Gravity.TOP | Gravity.END);
        pauseLayout.setMargins(0, dp(12), dp(14), 0);
        decor.addView(pauseButton, pauseLayout);
        pauseButton.setOnClickListener(view -> showPauseMenu());
    }

    private void addCreditsEntry() {
        ViewGroup decor = decorGroup();
        if (decor == null) return;

        TextView button = new TextView(this);
        button.setText("CREDITS");
        button.setTextColor(Color.WHITE);
        button.setTextSize(12.0f);
        button.setTypeface(Typeface.DEFAULT, Typeface.BOLD);
        button.setGravity(Gravity.CENTER);
        button.setPadding(dp(14), dp(8), dp(14), dp(8));
        button.setClickable(true);
        button.setFocusable(true);
        button.setElevation(dp(8));

        GradientDrawable background = new GradientDrawable();
        background.setColor(Color.argb(226, 8, 18, 42));
        background.setCornerRadius(dp(10));
        background.setStroke(dp(1), Color.argb(210, 95, 181, 255));
        button.setBackground(background);

        FrameLayout.LayoutParams layout = new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, dp(40), Gravity.TOP | Gravity.END);
        layout.setMargins(0, dp(14), dp(14), 0);
        decor.addView(button, layout);
        button.setOnClickListener(view -> showCredits());
    }

    private void showCredits() {
        String message =
                "NEONDRIFT — CREDITS & LICENSES\n\n" +
                "CAR TIRE SQUEAL / SKID\n" +
                "“Car tire squeal skid loop” by audible-edge (Tom Haigh).\n" +
                "OpenGameArt.org: https://opengameart.org/content/car-tire-squeal-skid-loop\n" +
                "License: Creative Commons Attribution 3.0 (CC-BY 3.0):\n" +
                "https://creativecommons.org/licenses/by/3.0/\n" +
                "Original WAV used unchanged.\n\n" +
                "LOW POLY RACE TRACK\n" +
                "“Low poly race track” by elhayel77, Sketchfab.\n" +
                "https://sketchfab.com/3d-models/low-poly-race-track-d672faf6f9674ca1833921dba1984a9c\n" +
                "License: Creative Commons Attribution 4.0 International (CC BY 4.0).\n\n" +
                "SUPERTUXKART SOUND EFFECT SOURCE BANK\n" +
                "Uploaded by Scribe — OpenGameArt.org — CC0.\n" +
                "https://opengameart.org/content/supertuxkart-sound-effects\n" +
                "The source bank is packaged unchanged and is not auto-played as one sound.\n\n" +
                "KENNEY CAR KIT 3.1\n" +
                "25 vehicle GLB models and their shared colormap — CC0 1.0 Universal.\n" +
                "https://kenney.nl/\n\n" +
                "KENNEY MOBILE CONTROLS 1.0\n" +
                "Touch-control images — CC0 1.0 Universal.\n" +
                "https://kenney.nl/\n\n" +
                "ENGINE SOUND LOOPS\n" +
                "domasx2 — Racing Car Engine Sound Loops — CC0.\n" +
                "https://opengameart.org/content/racing-car-engine-sound-loops\n\n" +
                "MENU / DRIFT MUSIC & RACE JINGLES\n" +
                "MintoDog — OpenGameArt.org — CC0. Original MP3 tracks and extracted jingle members are not re-encoded or cut.";
        TextView text = new TextView(this);
        text.setText(message);
        text.setTextColor(Color.WHITE);
        text.setTextSize(14.0f);
        text.setPadding(dp(20), dp(16), dp(20), dp(16));
        Linkify.addLinks(text, Linkify.WEB_URLS);
        text.setMovementMethod(LinkMovementMethod.getInstance());

        ScrollView scroll = new ScrollView(this);
        scroll.setFillViewport(false);
        scroll.addView(text);

        AlertDialog dialog = new AlertDialog.Builder(this)
                .setTitle("Credits")
                .setView(scroll)
                .setPositiveButton("Close", null)
                .create();
        dialog.show();
    }
}
