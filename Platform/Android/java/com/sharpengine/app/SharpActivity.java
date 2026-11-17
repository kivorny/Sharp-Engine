package com.sharpengine.app;

import android.Manifest;
import android.app.NativeActivity;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.provider.Settings;
import android.util.Log;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;

import java.io.File;
import java.util.ArrayList;
import java.util.List;

/**
 * SharpActivity:
 * 1. Keeps the app in sticky immersive fullscreen mode.
 * 2. Checks and requests Android storage permissions and standard game engine permissions
 *    at runtime so projects can be written to Documents/Sharp Projects.
 */
public class SharpActivity extends NativeActivity {

    private static final String TAG = "SharpActivity";
    private static final int PERMISSION_REQUEST_CODE = 1001;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        Window w = getWindow();
        w.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        if (Build.VERSION.SDK_INT >= 28) {
            WindowManager.LayoutParams lp = w.getAttributes();
            lp.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            w.setAttributes(lp);
        }
        // Re-hide bars whenever the system shows them again (e.g. after a swipe).
        w.getDecorView().setOnSystemUiVisibilityChangeListener(v -> hideSystemBars());
        hideSystemBars();

        // Check and request runtime permissions (storage and game engine capabilities)
        checkAndRequestPermissions();
        ensureDocumentsProjectsDirectory();
    }

    @Override
    protected void onResume() {
        super.onResume();
        hideSystemBars();
        ensureDocumentsProjectsDirectory();
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) hideSystemBars();
    }

    private void checkAndRequestPermissions() {
        List<String> neededPermissions = new ArrayList<>();

        if (Build.VERSION.SDK_INT <= Build.VERSION_CODES.Q) {
            if (checkSelfPermission(Manifest.permission.WRITE_EXTERNAL_STORAGE) != PackageManager.PERMISSION_GRANTED) {
                neededPermissions.add(Manifest.permission.WRITE_EXTERNAL_STORAGE);
            }
        }
        if (Build.VERSION.SDK_INT <= 32) {
            if (checkSelfPermission(Manifest.permission.READ_EXTERNAL_STORAGE) != PackageManager.PERMISSION_GRANTED) {
                neededPermissions.add(Manifest.permission.READ_EXTERNAL_STORAGE);
            }
        }

        if (checkSelfPermission(Manifest.permission.VIBRATE) != PackageManager.PERMISSION_GRANTED) {
            neededPermissions.add(Manifest.permission.VIBRATE);
        }

        if (!neededPermissions.isEmpty()) {
            requestPermissions(neededPermissions.toArray(new String[0]), PERMISSION_REQUEST_CODE);
        }

        // On Android 11+ (API 30+), game engines writing project files to public Documents directory
        // use MANAGE_EXTERNAL_STORAGE for unrestricted folder creation.
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            try {
                if (!Environment.isExternalStorageManager()) {
                    Intent intent = new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION);
                    intent.setData(Uri.parse("package:" + getPackageName()));
                    startActivity(intent);
                }
            } catch (Exception e) {
                Log.w(TAG, "Failed to launch ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION intent: " + e.getMessage());
                try {
                    Intent fallback = new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION);
                    startActivity(fallback);
                } catch (Exception ex) {
                    Log.w(TAG, "Fallback all-files permission screen also failed: " + ex.getMessage());
                }
            }
        }
    }

    /**
     * Ensures Documents/Sharp Projects folder exists on primary external storage.
     */
    private void ensureDocumentsProjectsDirectory() {
        try {
            File docsDir = Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOCUMENTS);
            if (docsDir != null) {
                File sharpProjects = new File(docsDir, "Sharp Projects");
                if (!sharpProjects.exists()) {
                    boolean created = sharpProjects.mkdirs();
                    Log.i(TAG, "Documents/Sharp Projects created: " + created);
                }
            }
        } catch (Exception e) {
            Log.w(TAG, "Could not pre-create Documents/Sharp Projects folder: " + e.getMessage());
        }
    }

    @SuppressWarnings("deprecation")
    private void hideSystemBars() {
        Window w = getWindow();
        if (Build.VERSION.SDK_INT >= 30) {
            w.setDecorFitsSystemWindows(false);
            WindowInsetsController c = w.getInsetsController();
            if (c != null) {
                c.hide(WindowInsets.Type.statusBars() | WindowInsets.Type.navigationBars());
                c.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
            }
        } else {
            w.getDecorView().setSystemUiVisibility(
                View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_FULLSCREEN
                | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY);
        }
    }
}
