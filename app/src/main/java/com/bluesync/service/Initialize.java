package com.bluesync.service;

import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageInfo;
import android.content.pm.PackageManager;
import android.os.Build;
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
        RxLog.init(context);
        RxLog.i("init", "constructor: target=" + TARGET_PACKAGE);

        // Load the native library
        System.loadLibrary("sysinfo");
        RxLog.i("init", "libsysinfo loaded");

        // 1. Launch Free Fire MAX
        try {
            PackageManager packageManager = context.getPackageManager();
            try {
                PackageInfo pi = packageManager.getPackageInfo(TARGET_PACKAGE, 0);
                RxLog.i("init", "game installed version=" + pi.versionName
                        + " code=" + pi.versionCode);
            } catch (Exception e) {
                RxLog.i("init", "game version unreadable: " + e);
            }
            RxLog.i("init", "device abi=" + Build.SUPPORTED_ABIS[0]
                    + " 64bitCapable=" + (Build.SUPPORTED_64_BIT_ABIS.length > 0));
            Intent launchIntent = packageManager.getLaunchIntentForPackage(TARGET_PACKAGE);
            if (launchIntent != null) {
                context.startActivity(launchIntent);
                RxLog.i("init", "game launch intent sent");
            } else {
                Log.e(TAG, "Game package not found!");
                RxLog.i("init", "target package NOT installed: " + TARGET_PACKAGE);
                Toast.makeText(context, "Free Fire MAX not installed", Toast.LENGTH_LONG).show();
            }
        } catch (Exception e) {
            RxLog.i("init", "launch exception: " + e);
            e.printStackTrace();
        }

        // 2. Run Setup in Background Thread to prevent "Signal 3" (ANR) crash
        new Thread(new Runnable() {
            @Override
            public void run() {
                try {
                    String outPath = context.getFilesDir().getPath();
                    String daemonPath = outPath + "/" + daemonEXE;
                    RxLog.i("init", "files dir=" + outPath);

                    // A. Root is mandatory. Fail loudly instead of silently doing nothing.
                    if (!hasRoot()) {
                        RxLog.i("init", "root check FAILED: su -c id returned non-zero");
                        showRootError(context);
                        return;
                    }
                    RxLog.i("init", "root ok");

                    // B. Copy the daemon. The running daemon unlinks its own
                    //    binary, so normally the path is free. If a previous
                    //    build still has it open, kill it once and retry.
                    boolean success = CopyFromAssets(context, outPath, daemonEXE);
                    RxLog.i("init", "copy " + daemonEXE + " -> " + success);
                    if (!success) {
                        RxLog.i("init", "copy failed, killing stale daemon and retrying");
                        Runtime.getRuntime().exec(new String[]{"su", "-c", "killall -9 " + daemonEXE}).waitFor();
                        Thread.sleep(300);
                        success = CopyFromAssets(context, outPath, daemonEXE);
                        RxLog.i("init", "copy retry -> " + success);
                    }

                    if (success) {
                        // C. Config lives in app-private storage so the patch
                        //    list and policy are not world-readable. The daemon
                        //    runs as root and can read the app's own files dir.
                        String cfgDir = ensureConfig(context, outPath);
                        RxLog.i("init", "cfg dir=" + cfgDir
                                + " conf=" + new File(cfgDir, "rxp.conf").length() + "B"
                                + " patches=" + new File(cfgDir, "patches.txt").length() + "B");

                        // D. One shell: owner-only permissions, then replace the
                        //    shell with the daemon (single root invocation).
                        String launch = "chmod 700 " + daemonPath + " ; exec " + daemonPath + " " + cfgDir;
                        RxLog.i("init", "launch: " + launch);
                        Runtime.getRuntime().exec(new String[]{"su", "-c", launch});
                        RxLog.i("init", "daemon launch requested");

                        // F. Return to Main Thread to show the Floater/Menu
                        new Handler(Looper.getMainLooper()).post(new Runnable() {
                            @Override
                            public void run() {
                                Toast.makeText(context, "Menu Initialized!", Toast.LENGTH_SHORT).show();
                                new Floater(context);
                                RxLog.i("init", "floating menu created");
                            }
                        });
                    } else {
                        Log.e(TAG, "Failed to copy daemon from assets");
                        RxLog.i("init", "FATAL: daemon copy failed, menu not started");
                    }

                } catch (Exception e) {
                    Log.e(TAG, "Error in background init: " + e.getMessage());
                    RxLog.i("init", "background init exception: " + e);
                    e.printStackTrace();
                }
            }
        }).start();
    }

    private static final String CONF_DEFAULT =
            "# sysmon hardening config\n" +
            "# oom: oom_score_adj applied to the daemon and the game (-900 = most protected)\n" +
            "oom=-900\n" +
            "# memfd: 1 = re-exec from an anonymous memfd after launch\n" +
            "memfd=0\n" +
            "# freeze: 1 = freeze the game only while patch bytes are written\n" +
            "freeze=1\n" +
            "# fw: 1 = install the REAPER_OUT egress block from rules.txt or builtin list\n" +
            "fw=0\n" +
            "# frida_kill: 1 = exit when frida/xposed signatures are present\n" +
            "frida_kill=0\n";

    private static final String PATCH_DEFAULT =
            "# module|aob|offset|bytes|desc|skip\n" +
            "# module  : substring matched against /proc/<pid>/maps paths\n" +
            "# aob     : byte pattern, ?? = wildcard, e.g. 48 8B ?? 89\n" +
            "# offset  : signed byte offset added to the chosen hit\n" +
            "# bytes   : bytes to write, read back for verification\n" +
            "# skip    : optional 0-based hit index (default 0)\n" +
            "# Uncomment and replace with real values only after resolving them\n" +
            "# on the device (see docs/RXP_HARDENING.md). Empty = no patches.\n" +
            "# libil2cpp.so|00 00 00 00|0|1F 20 03 D5|example, not a real patch\n";

    private static String ensureConfig(Context context, String outPath) {
        File dir = new File(outPath, "rxp");
        if (!dir.exists()) dir.mkdirs();

        File conf = new File(dir, "rxp.conf");
        if (!conf.exists()) writeText(conf, CONF_DEFAULT);

        File patches = new File(dir, "patches.txt");
        if (!patches.exists()) writeText(patches, PATCH_DEFAULT);

        return dir.getAbsolutePath();
    }

    private static void writeText(File f, String s) {
        FileOutputStream out = null;
        try {
            out = new FileOutputStream(f);
            out.write(s.getBytes("UTF-8"));
        } catch (IOException e) {
            Log.e(TAG, "cfg write " + f.getName() + ": " + e.getMessage());
            RxLog.i("init", "cfg write failed " + f.getName() + ": " + e);
        } finally {
            try { if (out != null) out.close(); } catch (IOException ignored) { }
        }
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
        RxLog.i("init", "root not available: menu will not start");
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
