package com.drezz.neondrift;

import android.app.AlertDialog;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.BitmapDrawable;
import android.graphics.drawable.GradientDrawable;
import android.os.Bundle;
import android.text.method.LinkMovementMethod;
import android.text.util.Linkify;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.FrameLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import com.google.androidgamesdk.GameActivity;

import java.io.InputStream;

public final class MainActivity extends GameActivity {
    private boolean nativeLibraryLoaded;
    private boolean leftPressed;
    private boolean rightPressed;
    private boolean throttlePressed;
    private boolean brakePressed;
    private boolean handbrakePressed;

    private static native void nativeSetControls(
            float throttle, float brake, float steering, float handbrake);
    private static native void nativeSetCrashStagePath(String path);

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
        } catch (LinkageError error) {
            CrashDiagnostics.writeStage(this, "java: native library load or JNI setup failed");
            throw error;
        }
        CrashDiagnostics.writeStage(this, "java: native library loaded; before GameActivity super.onCreate");
        super.onCreate(savedInstanceState);
        CrashDiagnostics.writeStage(this, "java: GameActivity super.onCreate completed");
        addTouchControls();
        addCreditsEntry();
    }

    @Override
    protected void onResume() {
        super.onResume();
        CrashDiagnostics.writeStage(this, "java: Activity resumed");
    }

    @Override
    protected void onPause() {
        leftPressed = rightPressed = throttlePressed = false;
        brakePressed = handbrakePressed = false;
        sendControlState();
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
