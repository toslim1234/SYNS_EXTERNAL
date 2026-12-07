package com.bluesync.service;

import android.annotation.SuppressLint;
import android.annotation.TargetApi;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.ServiceConnection;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.PixelFormat;
import android.graphics.PorterDuff;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.os.Build;
import android.os.Handler;
import android.os.IBinder;
import android.os.Looper;
import android.os.Message;
import android.os.Messenger;
import android.os.RemoteException;
import android.text.Html;
import android.util.Base64;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.TextView;
import android.widget.Toast;

import java.io.InputStream;
import android.os.AsyncTask;
import java.io.IOException;
import android.content.res.AssetManager;
import android.content.SharedPreferences;
import com.topjohnwu.superuser.ipc.RootService;
import java.util.HashMap;
import java.util.Map;
import java.util.Timer;

import android.app.Service;  // ← নতুন import

public class Floater extends Service {  // ← extends Service যোগ

    // ← no-arg constructor (Lint requirement)
    public Floater() {
    }

    // বাকি সব code হুবহু আগের মতো...

    //Callbacks
    private static MSGConnection conn;
    private static Messenger remoteMessenger;
    private static final Messenger myMessenger = new Messenger(new Handler(Looper.getMainLooper(), null));

    //Native Functions
    public static native void Functions();
    public static native void ChangesID(int ID, int Value);
    public static native void ftKZXivSr(Context context);
    public static native String getBase64Icon();

    public static boolean serviceTestQueued;
    private Timer timer;
    public static int SCREEN_WIDTH = 0;
    public static int SCREEN_HEIGHT = 0;

    // Save Settings
    private static final String PREFS_NAME = "RegeditSettings";
    private static final Map<Integer, SwitchStyle> switchViews = new HashMap<>();
    private static final Map<Integer, SeekBar> seekbarViews = new HashMap<>();

    public static int Width() { return SCREEN_WIDTH; }
    public static int Height() { return SCREEN_HEIGHT; }

    public IBinder onBind(Intent intent) { return null; }

    // ── Dark Red Theme Design Tokens ──────────────────────────────────────────────
    // Dark theme with rich red accents
    private static final int COLOR_BG_DEEP    = 0xFF0A0808;      // Deepest background
    private static final int COLOR_BG_PANEL   = 0xFF120C0C;      // Main panel
    private static final int COLOR_BG_HEADER  = 0xFF1A0A0A;      // Header background
    private static final int COLOR_BG_ITEM    = 0xFF1F0D0D;      // Row background
    private static final int COLOR_BG_ITEM2   = 0xFF1A0B0B;      // Alternate row
    private static final int COLOR_BG_CAT     = 0xFF150909;      // Category bar
    private static final int COLOR_BORDER     = 0xFF3A1515;      // Subtle border
    
    // Vibrant accent - Red gradient
    private static final int COLOR_ACCENT     = 0xFFFF2D2D;      // Primary red
    private static final int COLOR_ACCENT2    = 0xFFCC0000;      // Secondary dark red
    private static final int COLOR_ACCENT_DIM = 0xFF661111;      // Dim accent
    private static final int COLOR_ACCENT_GLOW= 0x33FF2D2D;      // Glow overlay
    private static final int COLOR_ACCENT_LIGHT = 0xFFFF5555;    // Light red
    
    // Status indicators
    private static final int COLOR_ONLINE     = 0xFF00FF88;      // Online dot
    private static final int COLOR_OFFLINE    = 0xFFFF4444;      // Offline
    
    // Text colors
    private static final int COLOR_TEXT_WHITE = 0xFFF5E8E8;
    private static final int COLOR_TEXT_GREY  = 0xFFCC9999;
    private static final int COLOR_TEXT_DIM   = 0xFF885555;
    
    // Button colors
    private static final int COLOR_CLOSE_BTN  = 0xFF1A0A0A;
    private static final int COLOR_CLOSE_BDR  = 0xFFFF2D2D;

    // Keep for seekbar compatibility
    public static int PrimaryColor = 0xFFFF2D2D;

    private static Context context;
    private static Utils utils;

    public Bitmap getBitmapFromAssets(Context context, String fileName) {
        AssetManager assetManager = context.getAssets();
        InputStream istr;
        Bitmap bitmap = null;
        try {
            istr = assetManager.open(fileName);
            bitmap = BitmapFactory.decodeStream(istr);
        } catch (IOException e) { e.printStackTrace(); }
        return bitmap;
    }

    private Bitmap base64ToBitmap(String base64Str) {
        try {
            byte[] decodedBytes = Base64.decode(base64Str, Base64.DEFAULT);
            return BitmapFactory.decodeByteArray(decodedBytes, 0, decodedBytes.length);
        } catch (Exception e) { e.printStackTrace(); return null; }
    }

    //Window System Part
    private WindowManager windowManager;
    private WindowManager.LayoutParams windowManagerParams;
    private FrameLayout frameLayout;
    private static boolean isRunning = false;

    private class LoadImageTask extends AsyncTask<String, Void, Bitmap> {
        private ImageView imageView;
        public LoadImageTask(ImageView imageView) { this.imageView = imageView; }
        protected Bitmap doInBackground(String... urls) {
            Bitmap bitmap = null;
            try {
                InputStream in = new java.net.URL(urls[0]).openStream();
                bitmap = BitmapFactory.decodeStream(in);
            } catch (Exception e) { e.printStackTrace(); }
            return bitmap;
        }
        protected void onPostExecute(Bitmap result) {
            if (result != null) imageView.setImageBitmap(result);
        }
    }

    ESPView drawView;
    WindowManager.LayoutParams windowManagerDrawViewParams;
    public static native void PxbftKZXivSr(ESPView espView, Canvas canvas, int width, int height);

    public void DrawCanvas() {
        drawView = new ESPView(context);
        windowManagerDrawViewParams = new WindowManager.LayoutParams(-1, -1, this.getLayoutType(), 56, -3);
        windowManagerDrawViewParams.gravity = Gravity.TOP | Gravity.START;
        windowManagerDrawViewParams.x = 0;
        windowManagerDrawViewParams.y = 0;
        windowManagerDrawViewParams.alpha = 0.8f;
        windowManager.addView(drawView, windowManagerDrawViewParams);
        startOverlayWatchdog();
    }

    /* The game (or any app) can ask the system to suppress overlays above its
     * own window. When that happens the ESP layer vanishes and looks exactly
     * like a broken offset, so the log records the transition instead of
     * leaving it a guess. A run of "hidden" lines is the difference between a
     * wrong pointer and the game deliberately hiding us. */
    private void startOverlayWatchdog() {
        final Handler h = new Handler(Looper.getMainLooper());
        final boolean[] last = {true};
        h.postDelayed(new Runnable() {
            @Override
            public void run() {
                boolean visible = false;
                if (drawView != null) {
                    android.graphics.Rect r = new android.graphics.Rect();
                    visible = drawView.isShown() && drawView.getGlobalVisibleRect(r);
                }
                if (visible != last[0]) {
                    last[0] = visible;
                    RxLog.i("overlay", visible
                            ? "draw view visible"
                            : "draw view hidden by the foreground app");
                }
                h.postDelayed(this, 1000);
            }
        }, 1500);
    }

    static LinearLayout container_features;

    private int getLayoutType() {
        if (Build.VERSION.SDK_INT >= 26) return 2038;
        if (Build.VERSION.SDK_INT >= 24) return 2002;
        if (Build.VERSION.SDK_INT >= 23) return 2005;
        return 2003;
    }

    public Floater(Context globContext) {
        context = globContext;
        utils = new Utils(context);
        RxLog.init(context);
        RxLog.i("ui", "Floater created");
        onCreate();
    }

    public void onCreate() {
        onCreateSystemWindow();
        onCreateTemplate();
    }

    // ── Helper: rounded drawable ──────────────────────────────────────
    private static GradientDrawable roundRect(int color, int radiusDp) {
        GradientDrawable gd = new GradientDrawable();
        gd.setColor(color);
        gd.setCornerRadius(utils.FixDP(radiusDp));
        return gd;
    }

    private static GradientDrawable roundRectStroke(int fill, int stroke, int radiusDp, int strokeDp) {
        GradientDrawable gd = new GradientDrawable();
        gd.setColor(fill);
        gd.setCornerRadius(utils.FixDP(radiusDp));
        gd.setStroke(utils.FixDP(strokeDp), stroke);
        return gd;
    }

    // ── Helper: Gradient background ──────────────────────────────────────
    private static GradientDrawable gradientBg(int[] colors, int radiusDp) {
        GradientDrawable gd = new GradientDrawable(
            GradientDrawable.Orientation.TL_BR, colors);
        gd.setCornerRadius(utils.FixDP(radiusDp));
        return gd;
    }

    // ── Helper: Red gradient with glow ──────────────────────────────────
    private static GradientDrawable redGradient(int radiusDp) {
        return gradientBg(new int[]{0xFF1A0808, 0xFF2D0A0A}, radiusDp);
    }

    // ── onCreateTemplate ─────────────────────────────────────────────
    @TargetApi(Build.VERSION_CODES.LOLLIPOP)
    public void onCreateTemplate() {

        // ── Outer panel with red glow border ───────────────────────────────
        GradientDrawable bg_panel = roundRectStroke(COLOR_BG_PANEL, COLOR_ACCENT_DIM, 12, 1);

        LinearLayout container = new LinearLayout(context);
        container.setOrientation(LinearLayout.VERTICAL);

        final LinearLayout container_menu = new LinearLayout(context);
        container_menu.setLayoutParams(new LinearLayout.LayoutParams(utils.FixDP(260), ViewGroup.LayoutParams.WRAP_CONTENT));
        container_menu.setOrientation(LinearLayout.VERTICAL);
        container_menu.setBackground(bg_panel);
        container_menu.setVisibility(View.GONE);

        // ── Floating icon with red glow effect ─────────────────────────────────────────
        String base64Icon = getBase64Icon();

        ImageBase64 icon_cheat = new ImageBase64(context);
        icon_cheat.setLayoutParams(new LinearLayout.LayoutParams(utils.FixDP(56), utils.FixDP(56)));

        if (base64Icon != null && !base64Icon.isEmpty()) {
            icon_cheat.setImageBase64(base64Icon);
        } else {
            GradientDrawable iconBg = gradientBg(
                new int[]{COLOR_ACCENT, COLOR_ACCENT2}, 14);
            iconBg.setStroke(utils.FixDP(2), COLOR_ACCENT_GLOW);
            icon_cheat.setBackground(iconBg);
        }
        icon_cheat.setOnTouchListener(onTouchListener());
        icon_cheat.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View view) {
                icon_cheat.setVisibility(View.GONE);
                container_menu.setVisibility(View.VISIBLE);
                RxLog.i("ui", "menu opened");
            }
        });

        // ── HEADER with red gradient ────────────────────────────────────────────────
        GradientDrawable bg_header = gradientBg(
            new int[]{0xFF1A0808, 0xFF2D0A0A}, 12);
        bg_header.setCornerRadii(new float[]{
            (float)utils.FixDP(12), (float)utils.FixDP(12),
            (float)utils.FixDP(12), (float)utils.FixDP(12),
            0f, 0f, 0f, 0f
        });

        LinearLayout container_top = new LinearLayout(context);
        LinearLayout.LayoutParams topLP = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, utils.FixDP(52));
        container_top.setLayoutParams(topLP);
        container_top.setPadding(utils.FixDP(12), utils.FixDP(8), utils.FixDP(12), utils.FixDP(8));
        container_top.setGravity(Gravity.CENTER_VERTICAL);
        container_top.setOrientation(LinearLayout.HORIZONTAL);
        container_top.setBackground(bg_header);

        // Glowing red accent bar (left edge)
        View accentBar = new View(context);
        LinearLayout.LayoutParams abLP = new LinearLayout.LayoutParams(utils.FixDP(4), utils.FixDP(32));
        abLP.setMargins(0, 0, utils.FixDP(10), 0);
        accentBar.setLayoutParams(abLP);
        GradientDrawable accentGrad = gradientBg(
            new int[]{COLOR_ACCENT, COLOR_ACCENT2}, 2);
        accentBar.setBackground(accentGrad);

        // Menu icon in header with red glow
        ImageBase64 icon_menu = new ImageBase64(context);
        LinearLayout.LayoutParams imLP = new LinearLayout.LayoutParams(utils.FixDP(30), utils.FixDP(30));
        imLP.setMargins(0, 0, utils.FixDP(8), 0);
        icon_menu.setLayoutParams(imLP);
        if (base64Icon != null && !base64Icon.isEmpty()) {
            icon_menu.setImageBase64(base64Icon);
        }
        // Add red glow overlay
        GradientDrawable glowOverlay = new GradientDrawable();
        glowOverlay.setColor(COLOR_ACCENT_GLOW);
        glowOverlay.setCornerRadius(utils.FixDP(15));
        icon_menu.setBackground(glowOverlay);

        // Title text column
        LinearLayout titleCol = new LinearLayout(context);
        titleCol.setLayoutParams(new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
        titleCol.setOrientation(LinearLayout.VERTICAL);

        TextView tv_title = new TextView(context);
        tv_title.setText("Sync Service");
        tv_title.setTextSize(12);
        tv_title.setTextColor(COLOR_TEXT_WHITE);
        tv_title.setTypeface(null, Typeface.BOLD);
        tv_title.setLetterSpacing(0.15f);

        TextView tv_sub = new TextView(context);
        String gameVer = "?";
        try {
            gameVer = context.getPackageManager()
                    .getPackageInfo("com.dts.freefiremax", 0).versionName;
        } catch (Exception ignored) { }
        tv_sub.setText("● Free Fire Max v" + gameVer);
        tv_sub.setTextSize(9);
        tv_sub.setTextColor(COLOR_ONLINE);
        tv_sub.setLetterSpacing(0.08f);

        titleCol.addView(tv_title);
        titleCol.addView(tv_sub);

        // Version badge with red theme
        GradientDrawable badgeBg = roundRectStroke(COLOR_ACCENT_DIM, COLOR_ACCENT, 12, 1);
        TextView tv_badge = new TextView(context);
        LinearLayout.LayoutParams badgeLP = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        badgeLP.setMargins(utils.FixDP(8), 0, 0, 0);
        tv_badge.setLayoutParams(badgeLP);
        tv_badge.setText("PRO");
        tv_badge.setTextSize(8);
        tv_badge.setTextColor(COLOR_ACCENT);
        tv_badge.setTypeface(null, Typeface.BOLD);
        tv_badge.setPadding(utils.FixDP(8), utils.FixDP(2), utils.FixDP(8), utils.FixDP(2));
        tv_badge.setBackground(badgeBg);

        // Settings icon (gear)
        GradientDrawable settingsBg = roundRectStroke(COLOR_ACCENT_DIM, COLOR_ACCENT, 6, 1);
        final TextView tv_settings = new TextView(context);
        LinearLayout.LayoutParams settingsLP = new LinearLayout.LayoutParams(
            utils.FixDP(28), utils.FixDP(28));
        settingsLP.setMargins(utils.FixDP(6), 0, 0, 0);
        tv_settings.setLayoutParams(settingsLP);
        tv_settings.setText("⚙");
        tv_settings.setTextSize(14);
        tv_settings.setTextColor(COLOR_ACCENT);
        tv_settings.setGravity(Gravity.CENTER);
        tv_settings.setBackground(settingsBg);

        // Log icon: opens the diagnostic panel (daemon.log + client.log)
        GradientDrawable logBtnBg = roundRectStroke(COLOR_ACCENT_DIM, COLOR_ACCENT, 6, 1);
        final TextView tv_log = new TextView(context);
        LinearLayout.LayoutParams logBtnLP = new LinearLayout.LayoutParams(
            utils.FixDP(34), utils.FixDP(28));
        logBtnLP.setMargins(utils.FixDP(6), 0, 0, 0);
        tv_log.setLayoutParams(logBtnLP);
        tv_log.setText("LOG");
        tv_log.setTextSize(8);
        tv_log.setTypeface(null, Typeface.BOLD);
        tv_log.setTextColor(COLOR_ACCENT);
        tv_log.setGravity(Gravity.CENTER);
        tv_log.setBackground(logBtnBg);

        container_top.addView(accentBar);
        container_top.addView(icon_menu);
        container_top.addView(titleCol);
        container_top.addView(tv_badge);
        container_top.addView(tv_log);
        container_top.addView(tv_settings);

        // ── Settings Page (inside FrameLayout, overlays features) ──────────────
        final LinearLayout settingsOverlay = new LinearLayout(context);
        settingsOverlay.setLayoutParams(new FrameLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        settingsOverlay.setOrientation(LinearLayout.VERTICAL);
        settingsOverlay.setBackgroundColor(0xFF0A0808);
        settingsOverlay.setVisibility(View.GONE);

        // Settings Header
        LinearLayout settingsHeader = new LinearLayout(context);
        settingsHeader.setLayoutParams(new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, utils.FixDP(40)));
        settingsHeader.setOrientation(LinearLayout.HORIZONTAL);
        settingsHeader.setGravity(Gravity.CENTER_VERTICAL);
        settingsHeader.setPadding(utils.FixDP(12), 0, utils.FixDP(12), 0);
        GradientDrawable settingsHeaderBg = gradientBg(new int[]{0xFF1A0808, 0xFF2D0A0A}, 0);
        settingsHeader.setBackground(settingsHeaderBg);

        TextView tvSettingsTitle = new TextView(context);
        tvSettingsTitle.setLayoutParams(new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
        tvSettingsTitle.setText("⚙ SETTINGS");
        tvSettingsTitle.setTextSize(11);
        tvSettingsTitle.setTextColor(COLOR_ACCENT);
        tvSettingsTitle.setTypeface(null, Typeface.BOLD);
        tvSettingsTitle.setLetterSpacing(0.1f);

        GradientDrawable closeBg = roundRectStroke(COLOR_ACCENT_DIM, COLOR_ACCENT, 6, 1);
        final TextView tvCloseSettings = new TextView(context);
        tvCloseSettings.setLayoutParams(new LinearLayout.LayoutParams(utils.FixDP(24), utils.FixDP(24)));
        tvCloseSettings.setText("✕");
        tvCloseSettings.setTextSize(12);
        tvCloseSettings.setTextColor(COLOR_ACCENT);
        tvCloseSettings.setGravity(Gravity.CENTER);
        tvCloseSettings.setBackground(closeBg);

        settingsHeader.addView(tvSettingsTitle);
        settingsHeader.addView(tvCloseSettings);

        // Settings Divider
        GradientDrawable settingsDividerGrad = gradientBg(
            new int[]{COLOR_ACCENT_GLOW, COLOR_ACCENT_DIM, COLOR_ACCENT_GLOW}, 0);
        View settingsDivider = new View(context);
        settingsDivider.setLayoutParams(new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, utils.FixDP(2)));
        settingsDivider.setBackground(settingsDividerGrad);

        // Settings content (no scroll needed - fits in 240dp)
        ScrollView settingsScroll = new ScrollView(context);
        settingsScroll.setLayoutParams(new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, 0, 1));

        LinearLayout settingsContent = new LinearLayout(context);
        settingsContent.setLayoutParams(new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        settingsContent.setOrientation(LinearLayout.VERTICAL);
        settingsContent.setPadding(utils.FixDP(8), utils.FixDP(8), utils.FixDP(8), utils.FixDP(8));

        // ── User Details Section ──────────────────────────────────────────────
        TextView tvUserTitle = new TextView(context);
        tvUserTitle.setLayoutParams(new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        tvUserTitle.setText("◆ USER DETAILS");
        tvUserTitle.setTextSize(9);
        tvUserTitle.setTextColor(COLOR_ACCENT);
        tvUserTitle.setTypeface(null, Typeface.BOLD);
        tvUserTitle.setLetterSpacing(0.1f);
        tvUserTitle.setPadding(0, 0, 0, utils.FixDP(8));
        settingsContent.addView(tvUserTitle);

        // Read real data from SharedPreferences
        SharedPreferences loginPrefs = context.getSharedPreferences("LoginPrefs", Context.MODE_PRIVATE);
        String savedUsername = loginPrefs.getString("username", "N/A");
        boolean isLoggedIn = loginPrefs.getBoolean("logged_in", false);
        String expiryDate = loginPrefs.getString("expiry_date", "N/A");

        // Key
        addDetailRow(settingsContent, "Key", savedUsername);

        // Phone Name
        String phoneName = android.os.Build.MANUFACTURER + " " + android.os.Build.MODEL;
        addDetailRow(settingsContent, "Phone Name", phoneName);

        // Key Status
        int statusColor = isLoggedIn ? COLOR_ONLINE : COLOR_OFFLINE;
        String statusText = isLoggedIn ? "● Active" : "● Inactive";
        addDetailRowColored(settingsContent, "Key Status", statusText, statusColor);

        // Android Version
        addDetailRow(settingsContent, "Android Version", "Android " + android.os.Build.VERSION.RELEASE);

        // Expiry Date
        int expiryColor = COLOR_ACCENT_LIGHT;
        if (expiryDate.equals("N/A") || expiryDate.isEmpty()) {
            expiryDate = "N/A";
            expiryColor = COLOR_TEXT_GREY;
        }
        addDetailRowColored(settingsContent, "Expire Date", expiryDate, expiryColor);

        // Footer
        TextView tvSettingsFooter = new TextView(context);
        tvSettingsFooter.setLayoutParams(new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        tvSettingsFooter.setText("Sync Service v2.127.1");
        tvSettingsFooter.setTextSize(8);
        tvSettingsFooter.setTextColor(COLOR_TEXT_DIM);
        tvSettingsFooter.setGravity(Gravity.CENTER);
        tvSettingsFooter.setPadding(0, utils.FixDP(10), 0, 0);
        settingsContent.addView(tvSettingsFooter);

        settingsScroll.addView(settingsContent);

        settingsOverlay.addView(settingsHeader);
        settingsOverlay.addView(settingsDivider);
        settingsOverlay.addView(settingsScroll);

        // ── Diagnostic Log Page (same overlay slot as settings) ────────────────
        final LinearLayout logOverlay = new LinearLayout(context);
        logOverlay.setLayoutParams(new FrameLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        logOverlay.setOrientation(LinearLayout.VERTICAL);
        logOverlay.setBackgroundColor(0xFF0A0808);
        logOverlay.setVisibility(View.GONE);

        LinearLayout logHeader = new LinearLayout(context);
        logHeader.setLayoutParams(new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, utils.FixDP(40)));
        logHeader.setOrientation(LinearLayout.HORIZONTAL);
        logHeader.setGravity(Gravity.CENTER_VERTICAL);
        logHeader.setPadding(utils.FixDP(12), 0, utils.FixDP(8), 0);
        GradientDrawable logHeaderBg = gradientBg(new int[]{0xFF1A0808, 0xFF2D0A0A}, 0);
        logHeader.setBackground(logHeaderBg);

        TextView tvLogTitle = new TextView(context);
        tvLogTitle.setLayoutParams(new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
        tvLogTitle.setText("◆ DIAGNOSTIC LOG");
        tvLogTitle.setTextSize(11);
        tvLogTitle.setTextColor(COLOR_ACCENT);
        tvLogTitle.setTypeface(null, Typeface.BOLD);
        tvLogTitle.setLetterSpacing(0.1f);

        final TextView tvLogRefresh = new TextView(context);
        LinearLayout.LayoutParams rfLP = new LinearLayout.LayoutParams(utils.FixDP(24), utils.FixDP(24));
        rfLP.setMargins(0, 0, utils.FixDP(6), 0);
        tvLogRefresh.setLayoutParams(rfLP);
        tvLogRefresh.setText("↻");
        tvLogRefresh.setTextSize(12);
        tvLogRefresh.setTextColor(COLOR_ACCENT);
        tvLogRefresh.setGravity(Gravity.CENTER);
        tvLogRefresh.setBackground(roundRectStroke(COLOR_ACCENT_DIM, COLOR_ACCENT, 6, 1));

        final TextView tvLogCopy = new TextView(context);
        LinearLayout.LayoutParams lcLP = new LinearLayout.LayoutParams(utils.FixDP(44), utils.FixDP(24));
        lcLP.setMargins(0, 0, utils.FixDP(6), 0);
        tvLogCopy.setLayoutParams(lcLP);
        tvLogCopy.setText("COPY");
        tvLogCopy.setTextSize(8);
        tvLogCopy.setTextColor(COLOR_ACCENT);
        tvLogCopy.setTypeface(null, Typeface.BOLD);
        tvLogCopy.setGravity(Gravity.CENTER);
        tvLogCopy.setBackground(roundRectStroke(COLOR_ACCENT_DIM, COLOR_ACCENT, 6, 1));

        final TextView tvLogClear = new TextView(context);
        LinearLayout.LayoutParams lrLP = new LinearLayout.LayoutParams(utils.FixDP(34), utils.FixDP(24));
        lrLP.setMargins(0, 0, utils.FixDP(6), 0);
        tvLogClear.setLayoutParams(lrLP);
        tvLogClear.setText("CLR");
        tvLogClear.setTextSize(8);
        tvLogClear.setTextColor(COLOR_ACCENT);
        tvLogClear.setTypeface(null, Typeface.BOLD);
        tvLogClear.setGravity(Gravity.CENTER);
        tvLogClear.setBackground(roundRectStroke(COLOR_ACCENT_DIM, COLOR_ACCENT, 6, 1));

        final TextView tvLogClose = new TextView(context);
        tvLogClose.setLayoutParams(new LinearLayout.LayoutParams(utils.FixDP(24), utils.FixDP(24)));
        tvLogClose.setText("✕");
        tvLogClose.setTextSize(12);
        tvLogClose.setTextColor(COLOR_ACCENT);
        tvLogClose.setGravity(Gravity.CENTER);
        tvLogClose.setBackground(roundRectStroke(COLOR_ACCENT_DIM, COLOR_ACCENT, 6, 1));

        logHeader.addView(tvLogTitle);
        logHeader.addView(tvLogRefresh);
        logHeader.addView(tvLogCopy);
        logHeader.addView(tvLogClear);
        logHeader.addView(tvLogClose);

        View logDivider = new View(context);
        logDivider.setLayoutParams(new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, utils.FixDP(2)));
        GradientDrawable logDivGrad = gradientBg(
            new int[]{COLOR_ACCENT_GLOW, COLOR_ACCENT_DIM, COLOR_ACCENT_GLOW}, 0);
        logDivider.setBackground(logDivGrad);

        final ScrollView logScroll = new ScrollView(context);
        logScroll.setLayoutParams(new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, 0, 1));

        final TextView tvLogBody = new TextView(context);
        tvLogBody.setLayoutParams(new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        tvLogBody.setTextSize(8);
        tvLogBody.setTypeface(Typeface.MONOSPACE);
        tvLogBody.setTextColor(COLOR_TEXT_GREY);
        tvLogBody.setTextIsSelectable(true);
        tvLogBody.setPadding(utils.FixDP(8), utils.FixDP(6), utils.FixDP(8), utils.FixDP(6));
        tvLogBody.setText("Tap LOG to load diagnostics.");

        logScroll.addView(tvLogBody);
        logOverlay.addView(logHeader);
        logOverlay.addView(logDivider);
        logOverlay.addView(logScroll);

        // Glowing red divider under header
        View headerDivider = new View(context);
        headerDivider.setLayoutParams(new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, utils.FixDP(2)));
        GradientDrawable dividerGrad = gradientBg(
            new int[]{COLOR_ACCENT_GLOW, COLOR_ACCENT_DIM, COLOR_ACCENT_GLOW}, 0);
        headerDivider.setBackground(dividerGrad);

        // ── CENTER SCROLL with dark red glass effect ─────────────────────────────────────────
        final LinearLayout container_center = new LinearLayout(context);
        container_center.setLayoutParams(new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, utils.FixDP(240)));
        container_center.setGravity(Gravity.CENTER);
        container_center.setPadding(0, utils.FixDP(4), 0, utils.FixDP(4));

        final ScrollView scrollView_center = new ScrollView(context);
        scrollView_center.setLayoutParams(new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        scrollView_center.setVerticalScrollBarEnabled(false);
        scrollView_center.setBackgroundColor(0x0AFF0000); // Red glass effect

        container_features = new LinearLayout(context);
        container_features.setLayoutParams(new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        container_features.setPadding(utils.FixDP(8), utils.FixDP(4), utils.FixDP(8), utils.FixDP(4));
        container_features.setOrientation(LinearLayout.VERTICAL);

        // ── Settings Page Swap ──────────────────
        tv_settings.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) {
                logOverlay.setVisibility(View.GONE);
                container_center.setVisibility(View.GONE);
                settingsOverlay.setVisibility(View.VISIBLE);
            }
        });

        tvCloseSettings.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) {
                settingsOverlay.setVisibility(View.GONE);
                container_center.setVisibility(View.VISIBLE);
            }
        });

        // ── Log Page Swap ────────────────────────
        tv_log.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) {
                container_center.setVisibility(View.GONE);
                settingsOverlay.setVisibility(View.GONE);
                logOverlay.setVisibility(View.VISIBLE);
                RxLog.i("ui", "log panel opened");
                refreshLog(tvLogBody, logScroll);
            }
        });

        tvLogRefresh.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) {
                refreshLog(tvLogBody, logScroll);
            }
        });

        tvLogCopy.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) {
                boolean ok = RxLog.copy(context, tvLogBody.getText().toString());
                Toast.makeText(context, ok ? "Log copied" : "Copy failed",
                        Toast.LENGTH_SHORT).show();
            }
        });

        tvLogClear.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) {
                RxLog.clear();
                refreshLog(tvLogBody, logScroll);
                Toast.makeText(context, "Log cleared", Toast.LENGTH_SHORT).show();
            }
        });

        tvLogClose.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) {
                logOverlay.setVisibility(View.GONE);
                container_center.setVisibility(View.VISIBLE);
            }
        });

        // ── BOTTOM BAR with red gradient ────────────────────────────────────────────
        View bottomDivider = new View(context);
        bottomDivider.setLayoutParams(new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, utils.FixDP(2)));
        GradientDrawable bottomDivGrad = gradientBg(
            new int[]{COLOR_ACCENT_GLOW, COLOR_ACCENT_DIM, COLOR_ACCENT_GLOW}, 0);
        bottomDivider.setBackground(bottomDivGrad);

        LinearLayout container_bottom = new LinearLayout(context);
        LinearLayout.LayoutParams botLP = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        container_bottom.setLayoutParams(botLP);
        container_bottom.setPadding(utils.FixDP(12), utils.FixDP(8), utils.FixDP(12), utils.FixDP(10));
        container_bottom.setOrientation(LinearLayout.HORIZONTAL);
        container_bottom.setGravity(Gravity.CENTER);
        container_bottom.setBackgroundColor(COLOR_BG_HEADER);
        container_bottom.setElevation(utils.FixDP(4));

        View statusDot = new View(context);
        LinearLayout.LayoutParams dotLP = new LinearLayout.LayoutParams(
            utils.FixDP(8), utils.FixDP(8));
        dotLP.setMargins(0, 0, utils.FixDP(8), 0);
        statusDot.setLayoutParams(dotLP);
        GradientDrawable dotBg = roundRect(COLOR_ONLINE, 4);
        statusDot.setBackground(dotBg);

        TextView statusTextBottom = new TextView(context);
        statusTextBottom.setLayoutParams(new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
        statusTextBottom.setText("System Ready");
        statusTextBottom.setTextSize(9);
        statusTextBottom.setTextColor(COLOR_TEXT_GREY);
        statusTextBottom.setTypeface(null, Typeface.ITALIC);

        // One-click full log copy, straight from the floating menu.
        GradientDrawable bg_copy_log = roundRectStroke(COLOR_CLOSE_BTN, COLOR_ACCENT, 8, 1);
        final TextView btn_copy_log = new TextView(context);
        LinearLayout.LayoutParams copyLogLP = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.WRAP_CONTENT, utils.FixDP(32));
        copyLogLP.setMargins(0, 0, utils.FixDP(6), 0);
        btn_copy_log.setLayoutParams(copyLogLP);
        btn_copy_log.setPadding(utils.FixDP(10), 0, utils.FixDP(10), 0);
        btn_copy_log.setText("COPY LOG");
        btn_copy_log.setTextSize(9);
        btn_copy_log.setTextColor(COLOR_ACCENT);
        btn_copy_log.setTypeface(null, Typeface.BOLD);
        btn_copy_log.setGravity(Gravity.CENTER);
        btn_copy_log.setBackground(bg_copy_log);
        btn_copy_log.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) {
                copyFullLog(btn_copy_log);
            }
        });

        GradientDrawable bg_hide = roundRectStroke(COLOR_CLOSE_BTN, COLOR_ACCENT, 8, 1);
        final Button btn_hide = new Button(context);
        LinearLayout.LayoutParams hideLP = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.WRAP_CONTENT, utils.FixDP(32));
        btn_hide.setLayoutParams(hideLP);
        btn_hide.setPadding(utils.FixDP(16), 0, utils.FixDP(16), 0);
        btn_hide.setText("HIDE");
        btn_hide.setTextSize(10);
        btn_hide.setTextColor(COLOR_ACCENT);
        btn_hide.setTypeface(null, Typeface.BOLD);
        btn_hide.setBackground(bg_hide);
        btn_hide.setElevation(utils.FixDP(2));
        btn_hide.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View view) {
                icon_cheat.setVisibility(View.VISIBLE);
                container_menu.setVisibility(View.GONE);
            }
        });

        container_bottom.addView(statusDot);
        container_bottom.addView(statusTextBottom);
        container_bottom.addView(btn_copy_log);
        container_bottom.addView(btn_hide);

        // ── Assemble hierarchy ────────────────────────────────────
        frameLayout.addView(container);
        container.addView(icon_cheat);
        container.addView(container_menu);

        // FrameLayout: features + settings same spot, only one visible at a time
        FrameLayout contentFrame = new FrameLayout(context);
        contentFrame.setLayoutParams(new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, utils.FixDP(240)));

        container_menu.addView(container_top);
        container_menu.addView(headerDivider);
        container_menu.addView(contentFrame);
        container_menu.addView(bottomDivider);
        container_menu.addView(container_bottom);

        contentFrame.addView(container_center);
        contentFrame.addView(settingsOverlay);
        contentFrame.addView(logOverlay);

        container_center.addView(scrollView_center);
        scrollView_center.addView(container_features);

        // Load features after short delay
        Handler handler = new Handler(Looper.getMainLooper());
        handler.postDelayed(new Runnable() {
            @Override public void run() {
                Functions();
                ftKZXivSr(context);
                loadSettings();
            }
        }, 5000);
    }

    // ── onCreateSystemWindow ─────────────────────────────────────────
    @SuppressLint("ClickableViewAccessibility")
    public void onCreateSystemWindow() {
        int LAYOUT_FLAG;
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            LAYOUT_FLAG = WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY;
        } else {
            LAYOUT_FLAG = WindowManager.LayoutParams.TYPE_PHONE;
        }

        frameLayout = new FrameLayout(context);
        frameLayout.setLayoutParams(new LinearLayout.LayoutParams(-2, -2));
        frameLayout.setOnTouchListener(onTouchListener());
        frameLayout.setAlpha(0.95f);

        windowManagerParams = new WindowManager.LayoutParams(
            WindowManager.LayoutParams.WRAP_CONTENT,
            WindowManager.LayoutParams.WRAP_CONTENT,
            LAYOUT_FLAG,
            WindowManager.LayoutParams.FLAG_NOT_TOUCH_MODAL |
            WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE |
            WindowManager.LayoutParams.FLAG_SPLIT_TOUCH,
            PixelFormat.TRANSLUCENT);
        windowManagerParams.gravity = Gravity.TOP | Gravity.LEFT;
        windowManagerParams.x = 15;
        windowManagerParams.y = 15;

        windowManager = (WindowManager) context.getSystemService(Context.WINDOW_SERVICE);
        DrawCanvas();
        windowManager.addView(frameLayout, windowManagerParams);
    }

    // ── onTouchListener ──────────────────────────────────────────────
    private View.OnTouchListener onTouchListener() {
        return new View.OnTouchListener() {
            private int x, y;
            @Override
            public boolean onTouch(View v, MotionEvent event) {
                switch (event.getAction()) {
                    case MotionEvent.ACTION_DOWN:
                        x = (int) event.getRawX();
                        y = (int) event.getRawY();
                        frameLayout.setAlpha(0.85f);
                        break;
                    case MotionEvent.ACTION_MOVE:
                        int nowX = (int) event.getRawX();
                        int nowY = (int) event.getRawY();
                        windowManagerParams.x += nowX - x;
                        windowManagerParams.y += nowY - y;
                        x = nowX; y = nowY;
                        windowManager.updateViewLayout(frameLayout, windowManagerParams);
                        break;
                    case MotionEvent.ACTION_UP:
                        frameLayout.setAlpha(0.95f);
                        break;
                }
                return false;
            }
        };
    }

    // ── One-click copy: full client + daemon + logcat snapshot ────────
    private static void copyFullLog(final TextView button) {
        final String label = "COPY LOG";
        final Context ctx = context;
        if (ctx == null) return;
        if (button != null) {
            if (!button.isEnabled()) return;
            button.setEnabled(false);
            button.setText("COPYING…");
        }
        RxLog.i("ui", "copy log requested (one click)");
        new Thread(new Runnable() {
            @Override public void run() {
                final String text = RxLog.snapshot(ctx, true);
                new Handler(Looper.getMainLooper()).post(new Runnable() {
                    @Override public void run() {
                        boolean ok = RxLog.copy(ctx, text);
                        if (button != null) {
                            button.setText(label);
                            button.setEnabled(true);
                        }
                        Toast.makeText(ctx, ok
                                ? "Log copied (" + text.length() + " chars)"
                                : "Copy failed", Toast.LENGTH_SHORT).show();
                        RxLog.i("ui", ok
                                ? "log copied to clipboard (" + text.length() + " chars)"
                                : "log copy failed");
                    }
                });
            }
        }).start();
    }

    // ── Diagnostic log: load a snapshot off the UI thread ─────────────
    private static void refreshLog(final TextView body, final ScrollView scroll) {
        body.setText("loading…");
        new Thread(new Runnable() {
            @Override public void run() {
                final String text = RxLog.snapshot(context, true);
                new Handler(Looper.getMainLooper()).post(new Runnable() {
                    @Override public void run() {
                        body.setText(text);
                        scroll.post(new Runnable() {
                            @Override public void run() { scroll.fullScroll(View.FOCUS_DOWN); }
                        });
                    }
                });
            }
        }).start();
    }

    // ── addCategory with red theme ──────────────────────────────────────────────────
    public static void addCategory(String name) {
        // Top spacer with subtle gradient
        View spacer = new View(context);
        LinearLayout.LayoutParams spLP = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, utils.FixDP(4));
        container_features.addView(spacer);
        spacer.setLayoutParams(spLP);

        // Modern category bar with red gradient
        GradientDrawable catBg = gradientBg(
            new int[]{0xFF1A0808, COLOR_BG_CAT}, 6);
        catBg.setStroke(utils.FixDP(1), COLOR_ACCENT_DIM);

        LinearLayout catRow = new LinearLayout(context);
        LinearLayout.LayoutParams catLP = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, utils.FixDP(32));
        catRow.setLayoutParams(catLP);
        catRow.setOrientation(LinearLayout.HORIZONTAL);
        catRow.setGravity(Gravity.CENTER_VERTICAL);
        catRow.setBackground(catBg);
        catRow.setPadding(utils.FixDP(8), 0, utils.FixDP(8), 0);

        // Animated red accent stripe
        View stripe = new View(context);
        LinearLayout.LayoutParams sLP = new LinearLayout.LayoutParams(
            utils.FixDP(4), ViewGroup.LayoutParams.MATCH_PARENT);
        stripe.setLayoutParams(sLP);
        GradientDrawable stripeGrad = gradientBg(
            new int[]{COLOR_ACCENT, COLOR_ACCENT2}, 2);
        stripe.setBackground(stripeGrad);

        // Spacer between stripe and text
        View stripeGap = new View(context);
        stripeGap.setLayoutParams(new LinearLayout.LayoutParams(utils.FixDP(10), 1));

        // Category label with icon
        TextView tv = new TextView(context);
        tv.setLayoutParams(new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
        tv.setText("◆ " + name.toUpperCase());
        tv.setTextSize(10);
        tv.setTextColor(COLOR_ACCENT);
        tv.setTypeface(null, Typeface.BOLD);
        tv.setLetterSpacing(0.2f);

        // Category count badge with red theme
        GradientDrawable countBg = roundRect(COLOR_ACCENT_DIM, 10);
        TextView tvCount = new TextView(context);
        LinearLayout.LayoutParams countLP = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        countLP.setMargins(utils.FixDP(8), 0, 0, 0);
        tvCount.setLayoutParams(countLP);
        tvCount.setText("●");
        tvCount.setTextSize(8);
        tvCount.setTextColor(COLOR_ACCENT);
        tvCount.setTypeface(null, Typeface.BOLD);
        tvCount.setPadding(utils.FixDP(6), utils.FixDP(1), utils.FixDP(6), utils.FixDP(1));
        tvCount.setBackground(countBg);

        catRow.addView(stripe);
        catRow.addView(stripeGap);
        catRow.addView(tv);
        catRow.addView(tvCount);
        container_features.addView(catRow);

        // Thin glowing red bottom line
        View sep = new View(context);
        LinearLayout.LayoutParams sepLP = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, utils.FixDP(1));
        sepLP.setMargins(0, utils.FixDP(2), 0, utils.FixDP(2));
        sep.setLayoutParams(sepLP);
        sep.setBackgroundColor(COLOR_ACCENT_DIM);
        container_features.addView(sep);
    }

    // ── addSwitch with red toggle ────────────────────────────────────────────────────
    public static void addSwitch(final String name, final int ID) {
        if (remoteMessenger == null) {
            serviceTestQueued = true;
            Intent intent = new Intent(context, RootServices.class);
            MSGConnection mSGConnection = new MSGConnection();
            conn = mSGConnection;
            RootService.bind(intent, (ServiceConnection) mSGConnection);
        }

        LinearLayout row = new LinearLayout(context);
        LinearLayout.LayoutParams rowLP = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, utils.FixDP(40));
        rowLP.setMargins(0, utils.FixDP(3), 0, 0);
        row.setLayoutParams(rowLP);
        row.setPadding(utils.FixDP(12), 0, utils.FixDP(10), 0);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setBackground(roundRectStroke(COLOR_BG_ITEM, COLOR_ACCENT_DIM, 8, 1));

        // Checkmark icon with red color
        TextView check = new TextView(context);
        LinearLayout.LayoutParams chLP = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        chLP.setMargins(0, 0, utils.FixDP(8), 0);
        check.setLayoutParams(chLP);
        check.setText("✓");
        check.setTextSize(14);
        check.setTextColor(COLOR_ACCENT);
        check.setTypeface(null, Typeface.BOLD);

        // Label
        TextView tv = new TextView(context);
        tv.setLayoutParams(new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
        tv.setGravity(Gravity.CENTER_VERTICAL);
        tv.setText(name);
        tv.setTextColor(COLOR_TEXT_WHITE);
        tv.setTextSize(10);
        tv.setTypeface(null, Typeface.NORMAL);

        // Modern switch with red theme
        final SwitchStyle sw = new SwitchStyle(context);
        sw.setLayoutParams(new LinearLayout.LayoutParams(utils.FixDP(50), utils.FixDP(28)));
        switchViews.put(ID, sw);
        sw.setOnCheckedChangeListener(new SwitchStyle.OnCheckedChangeListener() {
            @Override public void onCheckedChanged(SwitchStyle view, boolean isChecked) {
                RxLog.i("ui", "switch " + name + " (id=" + ID + ") -> " + isChecked);
                ChangesID(ID, 0);
            }
        });

        row.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View view) {
                // toggle() broadcasts; setChecked() does not, and a silent
                // visual flip was why tapping the label did nothing.
                sw.toggle();
            }
        });

        row.addView(check);
        row.addView(tv);
        row.addView(sw);
        container_features.addView(row);
    }

    // ── addSeekBar with red theme ───────────────────────────────────────────────────
    public static void addSeekBar(final String name, int value, int max, final String type, final int ID) {
        LinearLayout col = new LinearLayout(context);
        LinearLayout.LayoutParams colLP = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        colLP.setMargins(0, utils.FixDP(3), 0, 0);
        col.setLayoutParams(colLP);
        col.setPadding(utils.FixDP(12), utils.FixDP(8), utils.FixDP(12), utils.FixDP(8));
        col.setOrientation(LinearLayout.VERTICAL);
        col.setBackground(roundRectStroke(COLOR_BG_ITEM2, COLOR_ACCENT_DIM, 8, 1));

        // Label row with better spacing
        LinearLayout labelRow = new LinearLayout(context);
        labelRow.setLayoutParams(new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        labelRow.setOrientation(LinearLayout.HORIZONTAL);
        labelRow.setGravity(Gravity.CENTER_VERTICAL);

        final TextView tvName = new TextView(context);
        tvName.setLayoutParams(new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
        tvName.setTextSize(10);
        tvName.setTextColor(COLOR_TEXT_WHITE);
        tvName.setTypeface(null, Typeface.NORMAL);

        // Modern value badge with red gradient
        GradientDrawable valBg = gradientBg(
            new int[]{0xFF1A0808, COLOR_ACCENT_DIM}, 6);
        valBg.setStroke(utils.FixDP(1), COLOR_ACCENT);
        final TextView tvVal = new TextView(context);
        LinearLayout.LayoutParams valLP = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        valLP.setMargins(utils.FixDP(6), 0, 0, 0);
        tvVal.setLayoutParams(valLP);
        tvVal.setTextSize(9);
        tvVal.setTextColor(COLOR_ACCENT);
        tvVal.setTypeface(null, Typeface.BOLD);
        tvVal.setPadding(utils.FixDP(8), utils.FixDP(2), utils.FixDP(8), utils.FixDP(2));
        tvVal.setBackground(valBg);

        setSeekLabel(tvName, tvVal, name, value, type);

        labelRow.addView(tvName);
        labelRow.addView(tvVal);

        // Custom progress bar with red accent
        SeekBar seekBar = new SeekBar(context);
        LinearLayout.LayoutParams sbLP = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, utils.FixDP(22));
        sbLP.setMargins(0, utils.FixDP(4), 0, 0);
        seekBar.setLayoutParams(sbLP);
        seekBar.getThumb().setColorFilter(COLOR_ACCENT, PorterDuff.Mode.SRC_IN);
        seekBar.getProgressDrawable().setColorFilter(COLOR_ACCENT, PorterDuff.Mode.SRC_IN);
        seekBar.setProgress(value);
        seekBar.setMax(resolveMax(max, type));
        seekbarViews.put(ID, seekBar);

        seekBar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar sb, int i, boolean b) {
                setSeekLabel(tvName, tvVal, name, i, type);
                ChangesID(ID, i);
            }
            @Override public void onStartTrackingTouch(SeekBar sb) {
                RxLog.i("ui", "seek " + name + " (id=" + ID + ") drag start");
            }
            @Override public void onStopTrackingTouch(SeekBar sb) {
                RxLog.i("ui", "seek " + name + " (id=" + ID + ") -> " + sb.getProgress());
            }
        });

        col.addView(labelRow);
        col.addView(seekBar);
        container_features.addView(col);
    }

    // ── helpers ──────────────────────────────────────────────────────
    private static int resolveMax(int max, String type) {
        if (type.equals("Color"))    return 9;
        if (type.equals("BoxType"))  return 2;
        if (type.equals("LineType")) return 2;
        return max;
    }

    private static void setSeekLabel(TextView tvName, TextView tvVal, String name, int i, String type) {
        tvName.setText(name);
        if (type.equals("Color")) {
            String[] colorNames = {"White","Green","Blue","Red","Black","Yellow","Cyan","Magenta","Gray","Purple"};
            int[] colorHex = {0xFFFFFFFF, 0xFF00FF00, 0xFF0000FF, 0xFFFF0000, 0xFF808080,
                              0xFFFFFF00, 0xFF00FFFF, 0xFFFF00FF, 0xFF808080, 0xFFA020F0};
            if (i >= 0 && i < colorNames.length) {
                tvVal.setTextColor(colorHex[i]);
                tvVal.setText(colorNames[i]);
            }
        } else if (type.equals("BoxType")) {
            String[] boxTypes = {"Stroke","Filled","Corner"};
            tvVal.setTextColor(COLOR_ACCENT);
            tvVal.setText(i < boxTypes.length ? boxTypes[i] : String.valueOf(i));
        } else if (type.equals("LineType")) {
            String[] lineTypes = {"Top","Center","Bottom"};
            tvVal.setTextColor(COLOR_ACCENT);
            tvVal.setText(i < lineTypes.length ? lineTypes[i] : String.valueOf(i));
        } else {
            tvVal.setTextColor(COLOR_ACCENT);
            tvVal.setText(String.valueOf(i) + type);
        }
    }

    // ── Helper: Add Detail Row ────────────────────────────────────────────────
    private static void addDetailRow(LinearLayout parent, String label, String value) {
        GradientDrawable rowBg = roundRectStroke(COLOR_BG_ITEM, COLOR_ACCENT_DIM, 6, 1);
        LinearLayout row = new LinearLayout(context);
        LinearLayout.LayoutParams rowLP = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, utils.FixDP(36));
        rowLP.setMargins(0, 0, 0, utils.FixDP(4));
        row.setLayoutParams(rowLP);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setPadding(utils.FixDP(10), 0, utils.FixDP(10), 0);
        row.setBackground(rowBg);

        TextView tvLabel = new TextView(context);
        tvLabel.setLayoutParams(new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
        tvLabel.setText(label);
        tvLabel.setTextSize(9);
        tvLabel.setTextColor(COLOR_TEXT_GREY);

        TextView tvValue = new TextView(context);
        tvValue.setLayoutParams(new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        tvValue.setText(value);
        tvValue.setTextSize(9);
        tvValue.setTextColor(COLOR_TEXT_WHITE);
        tvValue.setTypeface(null, Typeface.BOLD);
        tvValue.setGravity(Gravity.END);

        row.addView(tvLabel);
        row.addView(tvValue);
        parent.addView(row);
    }

    private static void addDetailRowColored(LinearLayout parent, String label, String value, int valueColor) {
        GradientDrawable rowBg = roundRectStroke(COLOR_BG_ITEM, COLOR_ACCENT_DIM, 6, 1);
        LinearLayout row = new LinearLayout(context);
        LinearLayout.LayoutParams rowLP = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, utils.FixDP(36));
        rowLP.setMargins(0, 0, 0, utils.FixDP(4));
        row.setLayoutParams(rowLP);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setPadding(utils.FixDP(10), 0, utils.FixDP(10), 0);
        row.setBackground(rowBg);

        TextView tvLabel = new TextView(context);
        tvLabel.setLayoutParams(new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
        tvLabel.setText(label);
        tvLabel.setTextSize(9);
        tvLabel.setTextColor(COLOR_TEXT_GREY);

        TextView tvValue = new TextView(context);
        tvValue.setLayoutParams(new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        tvValue.setText(value);
        tvValue.setTextSize(9);
        tvValue.setTextColor(valueColor);
        tvValue.setTypeface(null, Typeface.BOLD);
        tvValue.setGravity(Gravity.END);

        row.addView(tvLabel);
        row.addView(tvValue);
        parent.addView(row);
    }

    // ── Save / Load / Reset Settings ────────────────────────────────────────
    public static void saveSettings() {
        SharedPreferences.Editor editor = context.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE).edit();
        for (Map.Entry<Integer, SwitchStyle> entry : switchViews.entrySet()) {
            editor.putBoolean("sw_" + entry.getKey(), entry.getValue().isChecked());
        }
        for (Map.Entry<Integer, SeekBar> entry : seekbarViews.entrySet()) {
            editor.putInt("sb_" + entry.getKey(), entry.getValue().getProgress());
        }
        editor.apply();
    }

    public static void loadSettings() {
        SharedPreferences prefs = context.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE);
        for (Map.Entry<Integer, SwitchStyle> entry : switchViews.entrySet()) {
            boolean saved = prefs.getBoolean("sw_" + entry.getKey(), false);
            boolean wasChecked = entry.getValue().isChecked();
            if (saved != wasChecked) {
                entry.getValue().setChecked(saved);
            }
            // SwitchStyle.setChecked() broadcasts with notify=false, so the
            // onCheckedChanged listener never runs during restore. Without
            // this call the switch shows ON after a restart while the native
            // flag and the daemon stay OFF, and every toggle looks dead.
            if (saved && !wasChecked) {
                ChangesID(entry.getKey(), 0);
            }
        }
        for (Map.Entry<Integer, SeekBar> entry : seekbarViews.entrySet()) {
            int saved = prefs.getInt("sb_" + entry.getKey(), -1);
            if (saved >= 0 && saved != entry.getValue().getProgress()) {
                entry.getValue().setProgress(saved);
            }
        }
    }

    public static void resetSettings() {
        SharedPreferences.Editor editor = context.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE).edit();
        editor.clear();
        editor.apply();
        for (Map.Entry<Integer, SwitchStyle> entry : switchViews.entrySet()) {
            if (entry.getValue().isChecked()) {
                entry.getValue().setChecked(false);
                ChangesID(entry.getKey(), 0);
            }
        }
        for (SeekBar sb : seekbarViews.values()) {
            sb.setProgress(0);
        }
    }

    // ── Funções / MSGConnection (unchanged) ──────────────────────────
    public static void Funçoes(String pkg, String lib, String offset, String hex) {
        Message message = Message.obtain(null, RootServices.MSG_GETINFO);
        message.getData().putString("pkg", pkg);
        message.getData().putString("fileSo", lib);
        message.getData().putInt("offset", Integer.decode(offset).intValue());
        message.getData().putString("hexNumber", hex);
        message.replyTo = myMessenger;
        try { remoteMessenger.send(message); }
        catch (RemoteException e) { /* silent */ }
    }

    public static class MSGConnection implements ServiceConnection {
        public void onServiceConnected(ComponentName name, IBinder service) {
            setRemoteMessenger(new Messenger(service));
            if (serviceTestQueued) serviceTestQueued = false;
        }
        public void onServiceDisconnected(ComponentName name) {
            setRemoteMessenger((Messenger) null);
        }
    }

    public static final void setRemoteMessenger(Messenger messenger) {
        remoteMessenger = messenger;
    }
}
