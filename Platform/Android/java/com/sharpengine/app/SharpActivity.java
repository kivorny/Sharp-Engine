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
import java.io.FileOutputStream;
import java.io.InputStream;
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
    private static final int LOGO_PICK_REQUEST_CODE = 1002;

    // Result of the logo picker, polled from native code.
    private static volatile String pickedLogoPath = null;
    private static volatile boolean logoPickDone = false;

    /** Called from native code (JNI) to open the system image picker. */
    public void openLogoPicker() {
        runOnUiThread(() -> {
            try {
                Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
                intent.addCategory(Intent.CATEGORY_OPENABLE);
                intent.setType("image/*");
                startActivityForResult(intent, LOGO_PICK_REQUEST_CODE);
            } catch (Exception e) {
                Log.w(TAG, "Failed to open logo picker: " + e.getMessage());
                logoPickDone = true;
            }
        });
    }

    /** Returns the picked logo path once, then clears it. Null if none yet. */
    public String consumePickedLogoPath() {
        if (!logoPickDone) return null;
        logoPickDone = false;
        String path = pickedLogoPath;
        pickedLogoPath = null;
        return path != null ? path : "";
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode != LOGO_PICK_REQUEST_CODE) return;
        pickedLogoPath = null;
        try {
            if (resultCode == RESULT_OK && data != null && data.getData() != null) {
                Uri uri = data.getData();
                String mime = getContentResolver().getType(uri);
                String ext = ".png";
                if (mime != null && mime.contains("jpeg")) ext = ".jpg";
                else if (mime != null && mime.contains("webp")) ext = ".webp";
                File dir = getExternalFilesDir(Environment.DIRECTORY_DOCUMENTS);
                if (dir != null) {
                    if (!dir.exists()) dir.mkdirs();
                    File out = new File(dir, "picked-logo" + ext);
                    try (InputStream in = getContentResolver().openInputStream(uri);
                         FileOutputStream fos = new FileOutputStream(out)) {
                        if (in != null) {
                            byte[] buffer = new byte[8192];
                            int read;
                            while ((read = in.read(buffer)) > 0) {
                                fos.write(buffer, 0, read);
                            }
                            pickedLogoPath = out.getAbsolutePath();
                        }
                    }
                }
            }
        } catch (Exception e) {
            Log.w(TAG, "Failed to copy picked logo: " + e.getMessage());
            pickedLogoPath = null;
        }
        logoPickDone = true;
    }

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

        // Exported games never ask for storage permission or create
        // project folders; only the editor does.
        if (!isExportedGame()) {
            checkAndRequestPermissions();
            ensureDocumentsProjectsDirectory();
        }
    }

    @Override
    protected void onResume() {
        super.onResume();
        hideSystemBars();
        if (!isExportedGame()) ensureDocumentsProjectsDirectory();
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) hideSystemBars();
    }

    private boolean isExportedGame() {
        try {
            getAssets().open("game/project.sharp").close();
            return true;
        } catch (Exception e) {
            return false;
        }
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
