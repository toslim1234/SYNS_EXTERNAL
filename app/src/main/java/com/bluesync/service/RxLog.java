package com.bluesync.service;

import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Context;
import android.util.Log;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.Locale;

/**
 * File-backed diagnostic log shared by the floating menu and the root daemon.
 *
 * The native daemon appends to <files>/rxp/daemon.log (see Hardening.cpp).
 * This class appends app-side steps to <files>/rxp/client.log. Both files live
 * in app-private storage, so the floating LOG panel can read them without any
 * extra permission and the user can copy the whole dump off the device.
 */
public final class RxLog {

    public static final String TAG = "RXP";
    private static final long MAX_BYTES = 256 * 1024;
    private static final int  READ_CAP  = 192 * 1024;
    private static final SimpleDateFormat TIME =
            new SimpleDateFormat("HH:mm:ss.SSS", Locale.US);

    private static File dir;
    private static File clientLog;
    private static File daemonLog;
    private static boolean ready;

    private RxLog() { }

    /** Creates the directory, trims old logs and records the first line. */
    public static synchronized void init(Context ctx) {
        if (ready || ctx == null) return;
        try {
            dir = new File(ctx.getFilesDir(), "rxp");
            if (!dir.exists()) dir.mkdirs();
            clientLog = new File(dir, "client.log");
            daemonLog = new File(dir, "daemon.log");
            trim(clientLog);
            trim(daemonLog);
            ready = true;
            i("app", "client log start pid=" + android.os.Process.myPid());
        } catch (Throwable t) {
            Log.e(TAG, "log init failed: " + t);
        }
    }

    public static File dir() { return dir; }
    public static File daemonFile() { return daemonLog; }

    /** Appends a timestamped line to client.log. Logcat mirrors are opt-in:
     *  a steady RXP tag in the log buffer is one more thing to find. */
    public static boolean LOGCAT = false;

    public static synchronized void i(String tag, String msg) {
        String line = TIME.format(new Date()) + " " + tag + ": " + msg;
        if (LOGCAT) Log.i(TAG, line);
        append(line + "\n");
    }

    public static void i(String msg) { i("app", msg); }

    private static synchronized void append(String line) {
        if (clientLog == null) return;
        FileOutputStream out = null;
        try {
            out = new FileOutputStream(clientLog, true);
            out.write(line.getBytes("UTF-8"));
        } catch (Throwable ignored) {
        } finally {
            try { if (out != null) out.close(); } catch (Throwable ignored) { }
        }
    }

    /**
     * Builds the text shown by the LOG panel.
     *
     * @param withRoot when true, falls back to `su -c cat` for a daemon.log the
     *                 app cannot read and appends recent `logcat -s RXP` lines.
     *                 Blocking, so call it off the UI thread.
     */
    public static String snapshot(Context ctx, boolean withRoot) {
        init(ctx);
        StringBuilder sb = new StringBuilder();
        sb.append("== app / client.log ==\n");
        String client = read(clientLog);
        sb.append(client == null || client.isEmpty() ? "(empty)\n" : client);
        if (client != null && client.length() > 0 && client.charAt(client.length() - 1) != '\n')
            sb.append('\n');

        sb.append("\n== daemon / daemon.log ==\n");
        String daemon = read(daemonLog);
        if ((daemon == null || daemon.isEmpty()) && withRoot && daemonLog != null) {
            daemon = runSu("cat '" + daemonLog.getAbsolutePath() + "' 2>&1", 6000);
        }
        if (daemon == null || daemon.isEmpty()) {
            sb.append("(missing: the daemon never reached Init(), root was denied, " +
                      "or an old sysmon binary without logging is packaged)\n");
        } else {
            sb.append(daemon);
            if (daemon.charAt(daemon.length() - 1) != '\n') sb.append('\n');
        }

        if (withRoot && LOGCAT) {
            sb.append("\n== logcat RXP ==\n");
            String lc = runSu("logcat -d -t 400 -s RXP", 6000);
            sb.append(lc == null || lc.isEmpty() ? "(empty)\n" : lc);
        }
        return sb.toString();
    }

    public static synchronized void clear() {
        truncate(clientLog);
        truncate(daemonLog);
        i("app", "log cleared");
    }

    public static boolean copy(Context ctx, String text) {
        try {
            ClipboardManager cm =
                    (ClipboardManager) ctx.getSystemService(Context.CLIPBOARD_SERVICE);
            if (cm == null || text == null) return false;
            cm.setPrimaryClip(ClipData.newPlainText("RXP log", text));
            return true;
        } catch (Throwable t) {
            Log.e(TAG, "clipboard: " + t);
            return false;
        }
    }

    /* ── helpers ─────────────────────────────────────────────────────────── */

    private static String read(File f) {
        if (f == null || !f.exists()) return null;
        InputStream in = null;
        try {
            in = new FileInputStream(f);
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            byte[] buf = new byte[4096];
            int n;
            while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
            String s = out.toString("UTF-8");
            if (s.length() > READ_CAP) s = s.substring(s.length() - READ_CAP);
            return s;
        } catch (Throwable t) {
            return null;
        } finally {
            try { if (in != null) in.close(); } catch (Throwable ignored) { }
        }
    }

    private static void trim(File f) {
        try {
            if (f != null && f.exists() && f.length() > MAX_BYTES) truncate(f);
        } catch (Throwable ignored) { }
    }

    private static void truncate(File f) {
        if (f == null) return;
        FileOutputStream out = null;
        try {
            out = new FileOutputStream(f, false);
            out.write(new byte[0]);
        } catch (Throwable ignored) {
        } finally {
            try { if (out != null) out.close(); } catch (Throwable ignored) { }
        }
    }

    /** Runs a root shell command with a hard timeout; returns stdout+stderr. */
    private static String runSu(final String cmd, final long timeoutMs) {
        final ByteArrayOutputStream out = new ByteArrayOutputStream();
        Thread t = new Thread(new Runnable() {
            @Override
            public void run() {
                Process p = null;
                try {
                    p = Runtime.getRuntime().exec(new String[]{"su", "-c", cmd});
                    InputStream in = p.getInputStream();
                    byte[] buf = new byte[4096];
                    int n;
                    while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
                    in.close();
                    p.waitFor();
                } catch (Throwable ignored) {
                } finally {
                    if (p != null) p.destroy();
                }
            }
        });
        t.start();
        try { t.join(timeoutMs); } catch (InterruptedException ignored) { }
        if (t.isAlive()) t.interrupt();
        try { return out.toString("UTF-8"); } catch (Throwable t2) { return ""; }
    }
}
