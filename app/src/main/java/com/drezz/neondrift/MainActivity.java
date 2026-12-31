package com.drezz.neondrift;

import android.content.res.AssetManager;
import android.os.Bundle;
import android.graphics.Color;
import android.view.Gravity;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.widget.FrameLayout;
import android.widget.TextView;

import com.google.androidgamesdk.GameActivity;

public final class MainActivity extends GameActivity
        implements SurfaceHolder.Callback {

    static {
        System.loadLibrary("neondrift");
    }

    private SurfaceView renderSurface;
    private boolean surfaceReady = false;
    private boolean activityResumed = false;

    private static native void nativeStart(Surface surface, AssetManager assets);
    private static native void nativeStop();

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        FrameLayout root = new FrameLayout(this);
        root.setBackgroundColor(Color.rgb(5, 8, 24));

        renderSurface = new SurfaceView(this);
        renderSurface.setZOrderOnTop(false);
        renderSurface.getHolder().addCallback(this);
        root.addView(renderSurface, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT,
                FrameLayout.LayoutParams.MATCH_PARENT));

        TextView title = new TextView(this);
        title.setText("NEONDRIFT");
        title.setTextColor(Color.rgb(70, 235, 255));
        title.setTextSize(28);
        title.setGravity(Gravity.CENTER);
        title.setLetterSpacing(0.18f);
        title.setShadowLayer(18f, 0f, 0f, Color.rgb(0, 170, 255));

        FrameLayout.LayoutParams titleParams = new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT,
                FrameLayout.LayoutParams.WRAP_CONTENT,
                Gravity.CENTER);
        root.addView(title, titleParams);

        TextView subtitle = new TextView(this);
        subtitle.setText("ENGINE BOOTSTRAP  /  STAGE 01");
        subtitle.setTextColor(Color.rgb(150, 165, 195));
        subtitle.setTextSize(11);
        subtitle.setGravity(Gravity.CENTER);

        FrameLayout.LayoutParams subtitleParams = new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT,
                FrameLayout.LayoutParams.WRAP_CONTENT,
                Gravity.CENTER_HORIZONTAL | Gravity.BOTTOM);
        subtitleParams.bottomMargin = 36;
        root.addView(subtitle, subtitleParams);

        setContentView(root);
    }

    private synchronized void startRendererIfReady() {
        if (activityResumed && surfaceReady && renderSurface != null) {
            Surface surface = renderSurface.getHolder().getSurface();
            if (surface != null && surface.isValid()) {
                nativeStart(surface, getAssets());
            }
        }
    }

    @Override
    public void surfaceCreated(SurfaceHolder holder) {
        surfaceReady = true;
        startRendererIfReady();
    }

    @Override
    public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
        startRendererIfReady();
    }

    @Override
    public synchronized void surfaceDestroyed(SurfaceHolder holder) {
        surfaceReady = false;
        nativeStop();
    }

    @Override
    protected synchronized void onResume() {
        super.onResume();
        activityResumed = true;
        startRendererIfReady();
    }

    @Override
    protected synchronized void onPause() {
        activityResumed = false;
        nativeStop();
        super.onPause();
    }

    @Override
    protected synchronized void onDestroy() {
        nativeStop();
        super.onDestroy();
    }
}
