package com.drezz.neondrift;

import android.app.AlertDialog;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.os.Bundle;
import android.text.method.LinkMovementMethod;
import android.text.util.Linkify;
import android.view.Gravity;
import android.view.ViewGroup;
import android.widget.FrameLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import com.google.androidgamesdk.GameActivity;

public final class MainActivity extends GameActivity {
    static {
        System.loadLibrary("neondrift");
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        addCreditsEntry();
    }

    private int dp(float value) {
        return Math.round(value * getResources().getDisplayMetrics().density);
    }

    // Android overlay entry keeps Credits reachable above the native GameActivity surface.
    private void addCreditsEntry() {
        if (!(getWindow().getDecorView() instanceof ViewGroup)) return;
        ViewGroup decor = (ViewGroup) getWindow().getDecorView();

        TextView button = new TextView(this);
        button.setText("CREDITS");
        button.setTextColor(Color.WHITE);
        button.setTextSize(12.0f);
        button.setTypeface(Typeface.DEFAULT, Typeface.BOLD);
        button.setGravity(Gravity.CENTER);
        button.setPadding(dp(14), dp(8), dp(14), dp(8));
        button.setClickable(true);
        button.setFocusable(true);
        button.setElevation(dp(6));

        GradientDrawable background = new GradientDrawable();
        background.setColor(Color.argb(226, 8, 18, 42));
        background.setCornerRadius(dp(10));
        background.setStroke(dp(1), Color.argb(210, 95, 181, 255));
        button.setBackground(background);

        FrameLayout.LayoutParams layout = new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT,
                dp(40),
                Gravity.TOP | Gravity.END);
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
                "License: Creative Commons Attribution 3.0 (CC BY 3.0):\n" +
                "https://creativecommons.org/licenses/by/3.0/\n" +
                "Used unchanged: no trimming, editing, or conversion.\n\n" +
                "SUPERTUXKART SOUND EFFECTS\n" +
                "Uploaded by Scribe — OpenGameArt.org.\n" +
                "https://opengameart.org/content/supertuxkart-sound-effects\n" +
                "License: CC0. Original MP3 retained unchanged.\n\n" +
                "ENGINE SOUND LOOPS\n" +
                "domasx2 — Racing Car Engine Sound Loops — CC0.\n" +
                "https://opengameart.org/content/racing-car-engine-sound-loops\n\n" +
                "MENU / DRIFT MUSIC & RACE JINGLES\n" +
                "MintoDog — OpenGameArt.org — CC0. Original MP3 tracks and extracted jingle members are not re-encoded or cut.\n\n" +
                "PLAYER CAR MODEL\n" +
                "Kenney Car Kit 3.1 — CC0 1.0 Universal.\n" +
                "https://kenney.nl/";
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
