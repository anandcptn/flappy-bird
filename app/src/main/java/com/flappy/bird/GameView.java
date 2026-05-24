package com.flappy.bird;

import android.content.Context;
import android.view.MotionEvent;
import android.view.SurfaceHolder;
import android.view.SurfaceView;

public class GameView extends SurfaceView implements SurfaceHolder.Callback, Runnable {

    static { System.loadLibrary("flappy_bird"); }

    private Thread renderThread;
    private volatile boolean running = false;

    public GameView(Context ctx) {
        super(ctx);
        getHolder().addCallback(this);
        setFocusable(true);
        nativeInit();
    }

    @Override public void surfaceCreated(SurfaceHolder h) {
        nativeSurfaceCreated(h.getSurface());
        running = true;
        renderThread = new Thread(this);
        renderThread.start();
    }

    @Override public void surfaceChanged(SurfaceHolder h, int fmt, int w, int hh) {
        nativeSurfaceChanged(w, hh);
    }

    @Override public void surfaceDestroyed(SurfaceHolder h) {
        running = false;
        try { renderThread.join(); } catch (InterruptedException ignored) {}
        nativeSurfaceDestroyed();
    }

    @Override public void run() {
        while (running) {
            nativeDrawFrame();
        }
    }

    @Override public boolean onTouchEvent(MotionEvent e) {
        if (e.getAction() == MotionEvent.ACTION_DOWN) nativeOnTap();
        return true;
    }

    // JNI
    native void nativeInit();
    native void nativeSurfaceCreated(Object surface);
    native void nativeSurfaceChanged(int w, int h);
    native void nativeDrawFrame();
    native void nativeSurfaceDestroyed();
    native void nativeOnTap();
    native String nativeGetStateLabel();
}
