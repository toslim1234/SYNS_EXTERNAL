package com.bluesync.service;

import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import android.widget.Toast;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;

public class Initialize {

    public String daemonEXE = "sysmon";
    public static String socket;
    private static final String TAG = "DAEMON_INIT";

    // This build targets Free Fire MAX only. The normal edition is not
    // supported, so it is neither launched nor matched by the daemon.
    private static final String TARGET_PACKAGE = "com.dts.freefiremax";

    public Initialize(final Context context) {
        // Load the native library
        System.loadLibrary("sysinfo");

        // 1. Launch Free Fire MAX
        try {
            PackageManager packageManager = context.getPackageManager();
            Intent launchIntent = packageManager.getLaunchIntentForPackage(TARGET_PACKAGE);
            if (launchIntent != null) {
                context.startActivity(launchIntent);
            } else {
                Log.e(TAG, "Game package not found!");
                Toast.makeText(context, "Free Fire MAX not installed", Toast.LENGTH_LONG).show();
            }
        } catch (Exception e) {
            e.printStackTrace();
        }

        // 2. Run Setup in Background Thread to prevent "Signal 3" (ANR) crash
        new Thread(new Runnable() {
            @Override
            public void run() {
                try {
                    String outPath = context.getFilesDir().getPath();
                    String daemonPath = outPath + "/" + daemonEXE;

                    // A. Root is mandatory. Fail loudly instead of silently doing nothing.
                    if (!hasRoot()) {
                        showRootError(context);
                        return;
                    }

                    // B. Copy the daemon. The running daemon unlinks its own
                    //    binary, so normally the path is free. If a previous
                    //    build still has it open, kill it once and retry.
                    boolean success = CopyFromAssets(context, outPath, daemonEXE);
                    if (!success) {
                        Runtime.getRuntime().exec(new String[]{"su", "-c", "killall -9 " + daemonEXE}).waitFor();
                        Thread.sleep(300);
                        success = CopyFromAssets(context, outPath, daemonEXE);
                    }

                    if (success) {
                        // C. One shell: owner-only permissions, then replace the
                        //    shell with the daemon (single root invocation).
                        String launch = "chmod 700 " + daemonPath + " ; exec " + daemonPath;
                        Runtime.getRuntime().exec(new String[]{"su", "-c", launch});

                        // F. Return to Main Thread to show the Floater/Menu
                        new Handler(Looper.getMainLooper()).post(new Runnable() {
                            @Override
                            public void run() {
                                Toast.makeText(context, "Menu Initialized!", Toast.LENGTH_SHORT).show();
                                new Floater(context);
                            }
                        });
                    } else {
                        Log.e(TAG, "Failed to copy daemon from assets");
                    }

                } catch (Exception e) {
                    Log.e(TAG, "Error in background init: " + e.getMessage());
                    e.printStackTrace();
                }
            }
        }).start();
    }

    private static boolean hasRoot() {
        try {
            Process p = Runtime.getRuntime().exec(new String[]{"su", "-c", "id"});
            return p.waitFor() == 0;
        } catch (Exception e) {
            return false;
        }
    }

    private static void showRootError(final Context context) {
        Log.e(TAG, "Root not available");
        new Handler(Looper.getMainLooper()).post(new Runnable() {
            @Override
            public void run() {
                Toast.makeText(context, "Root access is required", Toast.LENGTH_LONG).show();
            }
        });
    }

    /**
     * Safely copies the binary from the APK assets to the internal data folder.
     */
    public static boolean CopyFromAssets(Context ctx, String outPath, String fileName) {
        File file = new File(outPath);
        if (!file.exists()) {
            file.mkdirs();
        }
        
        InputStream inputStream = null;
        FileOutputStream fileOutputStream = null;
        
        try {
            inputStream = ctx.getAssets().open(fileName);
            File outFile = new File(file, fileName);
            fileOutputStream = new FileOutputStream(outFile);
            
            byte[] buffer = new byte[4096];
            int byteRead;
            while ((byteRead = inputStream.read(buffer)) != -1) {
                fileOutputStream.write(buffer, 0, byteRead);
            }
            
            fileOutputStream.flush();
            return true;
        } catch (IOException e) {
            Log.e(TAG, "Copy Error: " + e.getMessage());
            return false;
        } finally {
            try {
                if (inputStream != null) inputStream.close();
                if (fileOutputStream != null) fileOutputStream.close();
            } catch (IOException e) {
                // Ignore
            }
        }
    }
}
