package com.matyankass.d3showcase;

import android.app.NativeActivity;
import android.os.Build;
import android.os.Bundle;
import android.os.PowerManager;
import android.view.Display;
import android.view.View;
import android.view.WindowManager;

import java.util.Arrays;

/** NativeActivity that keeps the showcase full screen (immersive, under the cutout). */
public class ShowcaseActivity extends NativeActivity {
    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        WindowManager.LayoutParams lp = getWindow().getAttributes();
        lp.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
        getWindow().setAttributes(lp);
        hideSystemUi();
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) hideSystemUi();
    }

    /** Called from native code: Surface.ROTATION_* of the display (sensor axes are device-fixed). */
    @SuppressWarnings("deprecation")
    public int displayRotation() {
        return getWindowManager().getDefaultDisplay().getRotation();
    }

    /** Called from native code: refresh rate of the display, Hz. */
    @SuppressWarnings("deprecation")
    public float displayRefreshRate() {
        return getWindowManager().getDefaultDisplay().getRefreshRate();
    }

    /** Called from native code: refresh rates of the display at its present resolution, Hz. */
    @SuppressWarnings("deprecation")
    public float[] displayRefreshRates() {
        Display display = getWindowManager().getDefaultDisplay();
        Display.Mode now = display.getMode();
        Display.Mode[] modes = display.getSupportedModes();
        float[] rates = new float[modes.length];
        int n = 0;
        for (Display.Mode m : modes) if (sameSize(m, now)) rates[n++] = m.getRefreshRate();
        return Arrays.copyOf(rates, n);
    }

    /** Called from native code: asks for the display mode with this refresh rate; the system may refuse. */
    @SuppressWarnings("deprecation")
    public void requestRefreshRate(final float hz) {
        runOnUiThread(() -> {
            Display display = getWindowManager().getDefaultDisplay();
            Display.Mode now = display.getMode(), best = now;
            for (Display.Mode m : display.getSupportedModes())
                if (sameSize(m, now) && Math.abs(m.getRefreshRate() - hz) < Math.abs(best.getRefreshRate() - hz)) best = m;
            WindowManager.LayoutParams lp = getWindow().getAttributes();
            if (lp.preferredDisplayModeId == best.getModeId()) return;
            lp.preferredDisplayModeId = best.getModeId();
            getWindow().setAttributes(lp);
        });
    }

    private static boolean sameSize(Display.Mode a, Display.Mode b) {
        return a.getPhysicalWidth() == b.getPhysicalWidth() && a.getPhysicalHeight() == b.getPhysicalHeight();
    }

    /** Called from native code: PowerManager.THERMAL_STATUS_*, -1 where Android does not tell (before 10). */
    public int thermalStatus() {
        if (Build.VERSION.SDK_INT < 29) return -1;
        PowerManager pm = (PowerManager) getSystemService(POWER_SERVICE);
        return pm == null ? -1 : pm.getCurrentThermalStatus();
    }

    @SuppressWarnings("deprecation")
    private void hideSystemUi() {
        getWindow().getDecorView().setSystemUiVisibility(
                View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                        | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                        | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                        | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                        | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                        | View.SYSTEM_UI_FLAG_FULLSCREEN);
    }
}
