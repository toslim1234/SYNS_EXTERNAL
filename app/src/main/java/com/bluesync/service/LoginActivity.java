package com.bluesync.service;

import android.app.Activity;
import android.content.Context;
import android.content.SharedPreferences;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.os.Handler;
import android.view.Gravity;
import android.view.View;
import android.widget.Button;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.TextView;

import java.io.IOException;

public class LoginActivity {

    static {
        System.loadLibrary("sysinfo");
    }

    private static FrameLayout container;
    private static FrameLayout progressOverlay;
    private static ProgressBar progressBar;
    private static Button loginButton;
    private EditText etUser;
    private EditText etPass;

    public static TextView infoBoxText;
    public static LinearLayout infoBoxContainer;
    private static GradientDrawable gradientDrawable_infoBox;

    private SharedPreferences sharedPreferences;
    private String data_username;

    // ── Dark Red Theme Design Tokens ──────────────────────────────────────────────
    private static final int C_BG          = 0xFF0A0808;   // deep dark background
    private static final int C_CARD        = 0xFF120C0C;   // card surface
    private static final int C_CARD_TOP    = 0xFF0F0808;   // top/bottom strip
    private static final int C_BORDER      = 0xFF3A1515;   // outer border
    private static final int C_BORDER2     = 0xFF1E0A0A;   // inner divider
    private static final int C_RED         = 0xFFFF2D2D;   // primary accent - vibrant red
    private static final int C_RED_BRIGHT  = 0xFFFF4444;   // highlight / dot
    private static final int C_RED_DIM     = 0xFF661111;   // dim red (placeholder)
    private static final int C_RED_DRK     = 0xFF1A0A0A;   // infobox bg
    private static final int C_RED_GLOW    = 0x33FF2D2D;   // red glow
    private static final int C_INPUT_BG    = 0xFF0D0606;   // input field bg
    private static final int C_PFX_BG      = 0xFF0F0808;   // prefix icon bg
    private static final int C_TEXT_MAIN   = 0xFFF5E8E8;   // main text (warm white)
    private static final int C_TEXT_MUTED  = 0xFFCC9999;   // muted label
    private static final int C_TEXT_DIM    = 0xFF885555;   // very dim / footer

    public LoginActivity(final Context context) {
        sharedPreferences = context.getSharedPreferences("LoginPrefs", Context.MODE_PRIVATE);
        data_username = sharedPreferences.getString("username", "");
        container = new FrameLayout(context);
        container.setBackgroundColor(C_BG);
        ShowLoginScreen(context);
        ((Activity) context).setContentView(container);
        // No extra "su" prompt at login: root is requested once, when the
        // daemon is actually started (see Initialize).
    }

    public void ShowLoginScreen(final Context context) {
        Bitmap UserIcon = BitmapFactory.decodeByteArray(
                Images.imageBytesUser, 0, Images.imageBytesUser.length);

        int dp4   = Utils.dp(context, 4);
        int dp8   = Utils.dp(context, 8);
        int dp10  = Utils.dp(context, 10);
        int dp12  = Utils.dp(context, 12);
        int dp14  = Utils.dp(context, 14);
        int dp16  = Utils.dp(context, 16);
        int dp18  = Utils.dp(context, 18);
        int dp20  = Utils.dp(context, 20);
        int cardW = Utils.dp(context, 340);

        // ── Root ──────────────────────────────────────────────────────────────
        LinearLayout root = new LinearLayout(context);
        root.setLayoutParams(new FrameLayout.LayoutParams(-1, -1));
        root.setGravity(Gravity.CENTER);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setBackgroundColor(C_BG);

        // ── Card shape with glow border ────────────────────────────────────────
        GradientDrawable cardShape = new GradientDrawable();
        cardShape.setColor(C_CARD);
        cardShape.setCornerRadius(Utils.dp(context, 16));
        cardShape.setStroke(Utils.dp(context, 2), C_RED_DIM);

        // Card shadow glow
        GradientDrawable glowBg = new GradientDrawable();
        glowBg.setColor(C_RED_GLOW);
        glowBg.setCornerRadius(Utils.dp(context, 18));

        FrameLayout cardWrapper = new FrameLayout(context);
        cardWrapper.setLayoutParams(new LinearLayout.LayoutParams(cardW, -2));
        cardWrapper.setPadding(Utils.dp(context, 3), Utils.dp(context, 3), 
                               Utils.dp(context, 3), Utils.dp(context, 3));
        cardWrapper.setBackground(glowBg);

        LinearLayout card = new LinearLayout(context);
        LinearLayout.LayoutParams cardLP =
                new LinearLayout.LayoutParams(-1, LinearLayout.LayoutParams.WRAP_CONTENT);
        card.setLayoutParams(cardLP);
        card.setOrientation(LinearLayout.VERTICAL);
        card.setBackground(cardShape);
        card.setClipToOutline(true);
        card.setElevation(Utils.dp(context, 12));

        // ── TOP STRIP ─────────────────────────────────────────────────────────
        LinearLayout topStrip = makeHRow(context, -1, Utils.dp(context, 36));
        topStrip.setPadding(dp14, 0, dp14, 0);
        topStrip.setBackgroundColor(C_CARD_TOP);

        TextView sysId = makeLabel(context, "◆ Sync Service", 9, C_RED);
        sysId.setLetterSpacing(0.2f);
        applyBoldCondensed(sysId);
        sysId.setLayoutParams(new LinearLayout.LayoutParams(0, -2, 1f));

        // Status pill with glow
        LinearLayout pill = makeHRow(context, -2, -2);
        pill.setGravity(Gravity.CENTER_VERTICAL);

        // Glowing dot
        GradientDrawable dotShape = new GradientDrawable();
        dotShape.setShape(GradientDrawable.OVAL);
        dotShape.setColor(C_RED_BRIGHT);
        View dot = new View(context);
        LinearLayout.LayoutParams dotLP =
                new LinearLayout.LayoutParams(Utils.dp(context, 7), Utils.dp(context, 7));
        dotLP.setMargins(0, 0, Utils.dp(context, 5), 0);
        dot.setLayoutParams(dotLP);
        dot.setBackground(dotShape);

        // Glow behind dot
        GradientDrawable dotGlow = new GradientDrawable();
        dotGlow.setShape(GradientDrawable.OVAL);
        dotGlow.setColor(C_RED_GLOW);
        FrameLayout dotWrapper = new FrameLayout(context);
        dotWrapper.setLayoutParams(new LinearLayout.LayoutParams(Utils.dp(context, 15), Utils.dp(context, 15)));
        dotWrapper.setPadding(Utils.dp(context, 4), Utils.dp(context, 4), 
                              Utils.dp(context, 4), Utils.dp(context, 4));
        dotWrapper.setBackground(dotGlow);
        dotWrapper.addView(dot);

        TextView onlineTv = makeLabel(context, "ACTIVE", 8, C_RED_BRIGHT);
        onlineTv.setLetterSpacing(0.15f);
        applyBoldCondensed(onlineTv);
        pill.addView(dotWrapper);
        pill.addView(onlineTv);
        topStrip.addView(sysId);
        topStrip.addView(pill);
        card.addView(topStrip);

        // Glowing red scan line
        GradientDrawable scanGrad = new GradientDrawable(
                GradientDrawable.Orientation.LEFT_RIGHT,
                new int[]{0x00000000, C_RED, 0x00000000});
        View scanLine = new View(context);
        scanLine.setLayoutParams(new LinearLayout.LayoutParams(-1, Utils.dp(context, 2)));
        scanLine.setBackground(scanGrad);
        card.addView(scanLine);

        card.addView(makeLine(context, -1, Utils.dp(context, 1), C_BORDER2));

        // ── LOGO ZONE ─────────────────────────────────────────────────────────
        LinearLayout logoZone = new LinearLayout(context);
        logoZone.setOrientation(LinearLayout.VERTICAL);
        logoZone.setGravity(Gravity.CENTER_HORIZONTAL);
        logoZone.setPadding(dp20, Utils.dp(context, 24), dp20, dp18);
        logoZone.setBackgroundColor(C_CARD);

        // Avatar ring with glow
        GradientDrawable avatarRing = new GradientDrawable();
        avatarRing.setShape(GradientDrawable.OVAL);
        avatarRing.setColor(C_CARD);
        avatarRing.setStroke(Utils.dp(context, 2), C_RED);

        // Outer glow ring
        GradientDrawable avatarGlow = new GradientDrawable();
        avatarGlow.setShape(GradientDrawable.OVAL);
        avatarGlow.setColor(C_RED_GLOW);

        FrameLayout avatarWrapper = new FrameLayout(context);
        avatarWrapper.setLayoutParams(new LinearLayout.LayoutParams(
                Utils.dp(context, 64), Utils.dp(context, 64)));
        avatarWrapper.setPadding(Utils.dp(context, 3), Utils.dp(context, 3), 
                                 Utils.dp(context, 3), Utils.dp(context, 3));
        avatarWrapper.setBackground(avatarGlow);

        ImageView logoIcon = new ImageView(context);
        logoIcon.setLayoutParams(new FrameLayout.LayoutParams(-1, -1));
        logoIcon.setBackground(avatarRing);
        logoIcon.setPadding(dp12, dp12, dp12, dp12);
        logoIcon.setImageBitmap(UserIcon);
        logoIcon.setColorFilter(C_RED);
        avatarWrapper.addView(logoIcon);

        LinearLayout.LayoutParams iconLP =
                new LinearLayout.LayoutParams(Utils.dp(context, 58), Utils.dp(context, 58));
        iconLP.setMargins(0, 0, 0, dp12);
        avatarWrapper.setLayoutParams(iconLP);
        logoZone.addView(avatarWrapper);

        // Title: REGEDIT X PRO
        LinearLayout titleRow = makeHRow(context, -2, -2);
        titleRow.setGravity(Gravity.CENTER);

        TextView t1 = makeLabel(context, "BYTE", 24, C_RED);
        t1.setLetterSpacing(0.15f);
        applyBoldCondensed(t1);

        // PRO badge with red theme
        GradientDrawable badgeBg = new GradientDrawable();
        badgeBg.setColor(C_RED_DIM);
        badgeBg.setCornerRadius(Utils.dp(context, 12));
        badgeBg.setStroke(Utils.dp(context, 1), C_RED);

        TextView t2 = makeLabel(context, "FORCE", 12, C_RED_BRIGHT);
        t2.setLetterSpacing(0.15f);
        applyBoldCondensed(t2);
        t2.setPadding(Utils.dp(context, 8), Utils.dp(context, 2), 
                      Utils.dp(context, 8), Utils.dp(context, 2));
        t2.setBackground(badgeBg);

        LinearLayout.LayoutParams t2lp = new LinearLayout.LayoutParams(-2, -2);
        t2lp.setMargins(Utils.dp(context, 8), 0, 0, 0);
        t2.setLayoutParams(t2lp);

        titleRow.addView(t1);
        titleRow.addView(t2);
        logoZone.addView(titleRow);

        TextView logoSub = makeLabel(context, "AUTHENTICATED ACCESS MODULE", 8, C_TEXT_MUTED);
        logoSub.setLetterSpacing(0.2f);
        logoSub.setGravity(Gravity.CENTER);
        LinearLayout.LayoutParams subLP = new LinearLayout.LayoutParams(-2, -2);
        subLP.setMargins(0, Utils.dp(context, 6), 0, dp12);
        logoSub.setLayoutParams(subLP);
        logoZone.addView(logoSub);

        // Gradient divider with red glow
        GradientDrawable divGrd = new GradientDrawable(
                GradientDrawable.Orientation.LEFT_RIGHT,
                new int[]{0x00000000, C_RED, 0x00000000});
        View divLine = new View(context);
        LinearLayout.LayoutParams dlp =
                new LinearLayout.LayoutParams(Utils.dp(context, 160), Utils.dp(context, 2));
        dlp.gravity = Gravity.CENTER_HORIZONTAL;
        divLine.setLayoutParams(dlp);
        divLine.setBackground(divGrd);
        logoZone.addView(divLine);

        card.addView(logoZone);
        card.addView(makeLine(context, -1, Utils.dp(context, 1), C_BORDER2));

        // ── BODY ──────────────────────────────────────────────────────────────
        LinearLayout body = new LinearLayout(context);
        body.setOrientation(LinearLayout.VERTICAL);
        body.setBackgroundColor(C_CARD);
        body.setPadding(dp18, dp18, dp18, dp12);

        // Label with red accent
        LinearLayout labelRow = makeHRow(context, -1, -2);
        labelRow.setGravity(Gravity.CENTER_VERTICAL);
        
        View redDot = new View(context);
        LinearLayout.LayoutParams rdp = new LinearLayout.LayoutParams(
                Utils.dp(context, 3), Utils.dp(context, 12));
        rdp.setMargins(0, 0, Utils.dp(context, 8), 0);
        redDot.setLayoutParams(rdp);
        redDot.setBackgroundColor(C_RED);
        labelRow.addView(redDot);

        TextView fieldLbl = makeLabel(context, "OPERATOR ID", 9, C_TEXT_MUTED);
        fieldLbl.setLetterSpacing(0.18f);
        applyBoldCondensed(fieldLbl);
        labelRow.addView(fieldLbl);
        
        LinearLayout.LayoutParams flp = new LinearLayout.LayoutParams(-2, -2);
        flp.setMargins(0, 0, 0, Utils.dp(context, 6));
        labelRow.setLayoutParams(flp);
        body.addView(labelRow);

        // Input row with red border glow
        GradientDrawable inputBg = new GradientDrawable();
        inputBg.setColor(C_INPUT_BG);
        inputBg.setCornerRadius(Utils.dp(context, 10));
        inputBg.setStroke(Utils.dp(context, 1), C_RED_DIM);

        LinearLayout inputRow = makeHRow(context, -1, Utils.dp(context, 44));
        inputRow.setBackground(inputBg);
        inputRow.setClipToOutline(true);

        GradientDrawable prefixBg = new GradientDrawable();
        prefixBg.setColor(C_PFX_BG);
        prefixBg.setCornerRadii(new float[]{
                Utils.dp(context, 10), Utils.dp(context, 10),
                0, 0, 0, 0, Utils.dp(context, 10), Utils.dp(context, 10)
        });

        LinearLayout prefixBox = new LinearLayout(context);
        LinearLayout.LayoutParams pbLP =
                new LinearLayout.LayoutParams(Utils.dp(context, 42), -1);
        pbLP.setMargins(Utils.dp(context, 1), Utils.dp(context, 1), 0, Utils.dp(context, 1));
        prefixBox.setLayoutParams(pbLP);
        prefixBox.setGravity(Gravity.CENTER);
        prefixBox.setBackground(prefixBg);

        ImageView prefIcon = new ImageView(context);
        prefIcon.setLayoutParams(
                new LinearLayout.LayoutParams(Utils.dp(context, 18), Utils.dp(context, 18)));
        prefIcon.setImageBitmap(UserIcon);
        prefIcon.setColorFilter(C_RED);
        prefixBox.addView(prefIcon);

        etUser = new EditText(context);
        etUser.setLayoutParams(new LinearLayout.LayoutParams(0, -1, 1f));
        etUser.setHint("INSERT USERNAME...");
        etUser.setHintTextColor(C_RED_DIM);
        etUser.setText(data_username);
        etUser.setTextColor(C_RED_BRIGHT);
        etUser.setTextSize(12);
        etUser.setLetterSpacing(0.08f);
        etUser.setPadding(dp10, 0, dp10, 0);
        etUser.setBackground(null);
        etUser.setSingleLine();
        etUser.setTypeface(Typeface.create("sans-serif", Typeface.NORMAL));

        inputRow.addView(prefixBox);
        inputRow.addView(etUser);
        body.addView(inputRow);

        // Password field
        LinearLayout passwordRow = makeHRow(context, -1, Utils.dp(context, 44));
        passwordRow.setBackground(inputBg);
        passwordRow.setClipToOutline(true);

        LinearLayout prefixBox2 = new LinearLayout(context);
        LinearLayout.LayoutParams pbLP2 =
                new LinearLayout.LayoutParams(Utils.dp(context, 42), -1);
        pbLP2.setMargins(Utils.dp(context, 1), Utils.dp(context, 1), 0, Utils.dp(context, 1));
        prefixBox2.setLayoutParams(pbLP2);
        prefixBox2.setGravity(Gravity.CENTER);
        prefixBox2.setBackground(prefixBg);

        TextView lockIcon = makeLabel(context, "🔑", 14, C_RED);
        prefixBox2.addView(lockIcon);

        etPass = new EditText(context);
        etPass.setLayoutParams(new LinearLayout.LayoutParams(0, -1, 1f));
        etPass.setHint("INSERT PASSWORD...");
        etPass.setHintTextColor(C_RED_DIM);
        etPass.setTextColor(C_RED_BRIGHT);
        etPass.setTextSize(12);
        etPass.setLetterSpacing(0.08f);
        etPass.setPadding(dp10, 0, dp10, 0);
        etPass.setBackground(null);
        etPass.setSingleLine();
        etPass.setInputType(android.text.InputType.TYPE_CLASS_TEXT | android.text.InputType.TYPE_TEXT_VARIATION_PASSWORD);
        etPass.setTypeface(Typeface.create("sans-serif", Typeface.NORMAL));

        passwordRow.addView(prefixBox2);
        passwordRow.addView(etPass);
        body.addView(passwordRow);

        // Action row
        LinearLayout actionRow = makeHRow(context, -1, -2);
        LinearLayout.LayoutParams arp = new LinearLayout.LayoutParams(-1, -2);
        arp.setMargins(0, dp14, 0, 0);
        actionRow.setLayoutParams(arp);
        actionRow.setGravity(Gravity.CENTER_VERTICAL);

        TextView verTag = makeLabel(context, "BUILD // v2.0.0", 8, C_TEXT_DIM);
        verTag.setLetterSpacing(0.1f);
        verTag.setLayoutParams(new LinearLayout.LayoutParams(0, -2, 1f));

        // Login button with red gradient and glow
        GradientDrawable btnBg = new GradientDrawable(
                GradientDrawable.Orientation.TL_BR,
                new int[]{C_RED, 0xFFCC0000});
        btnBg.setCornerRadius(Utils.dp(context, 10));

        // Button glow
        GradientDrawable btnGlow = new GradientDrawable();
        btnGlow.setColor(C_RED_GLOW);
        btnGlow.setCornerRadius(Utils.dp(context, 12));

        FrameLayout btnWrapper = new FrameLayout(context);
        btnWrapper.setLayoutParams(
                new LinearLayout.LayoutParams(Utils.dp(context, 110), Utils.dp(context, 42)));
        btnWrapper.setPadding(Utils.dp(context, 2), Utils.dp(context, 2), 
                              Utils.dp(context, 2), Utils.dp(context, 2));
        btnWrapper.setBackground(btnGlow);

        loginButton = new Button(context);
        loginButton.setLayoutParams(new FrameLayout.LayoutParams(-1, -1));
        loginButton.setBackground(btnBg);
        loginButton.setText("ENTER");
        loginButton.setTextColor(0xFFFFFFFF);
        loginButton.setAllCaps(true);
        loginButton.setTextSize(11);
        loginButton.setLetterSpacing(0.18f);
        applyBoldCondensed(loginButton);

        loginButton.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                String username = etUser.getText().toString().trim();
                String password = etPass.getText().toString().trim();
                if (username.isEmpty()) {
                    ShowInfoBox(context, "ERROR: OPERATOR ID REQUIRED", "Error");
                    return;
                }
                if (password.isEmpty()) {
                    ShowInfoBox(context, "ERROR: PASSWORD REQUIRED", "Error");
                    return;
                }
                SharedPreferences.Editor editor = sharedPreferences.edit();
                editor.putString("username", username);
                editor.apply();
                showProgressBar(true);
                loginButton.setEnabled(false);
                if (context instanceof MainActivity) {
                    new Auth((MainActivity) context).execute(new String[]{username, password});
                }
            }
        });

        btnWrapper.addView(loginButton);
        actionRow.addView(verTag);
        actionRow.addView(btnWrapper);
        body.addView(actionRow);
        card.addView(body);

        // ── INFO BOX ──────────────────────────────────────────────────────────
        gradientDrawable_infoBox = new GradientDrawable();
        gradientDrawable_infoBox.setColor(C_RED_DRK);
        gradientDrawable_infoBox.setCornerRadius(Utils.dp(context, 10));
        gradientDrawable_infoBox.setStroke(Utils.dp(context, 1), C_RED_DIM);

        infoBoxContainer = new LinearLayout(context);
        LinearLayout.LayoutParams ibLP =
                new LinearLayout.LayoutParams(cardW, LinearLayout.LayoutParams.WRAP_CONTENT);
        ibLP.setMargins(0, Utils.dp(context, 10), 0, 0);
        infoBoxContainer.setLayoutParams(ibLP);
        infoBoxContainer.setVisibility(View.GONE);
        infoBoxContainer.setBackground(gradientDrawable_infoBox);
        infoBoxContainer.setPadding(dp14, Utils.dp(context, 10), dp14, Utils.dp(context, 10));

        // Info icon
        TextView infoIcon = makeLabel(context, "◆", 12, C_RED);
        infoIcon.setPadding(0, 0, Utils.dp(context, 8), 0);
        infoBoxContainer.addView(infoIcon);

        infoBoxText = new TextView(context);
        infoBoxText.setTextColor(C_RED_BRIGHT);
        infoBoxText.setTextSize(10);
        infoBoxText.setLetterSpacing(0.06f);
        infoBoxContainer.addView(infoBoxText);

        // ── BOTTOM STRIP ──────────────────────────────────────────────────────
        card.addView(makeLine(context, -1, Utils.dp(context, 1), C_BORDER2));

        LinearLayout bottomStrip = makeHRow(context, -1, Utils.dp(context, 38));
        bottomStrip.setPadding(dp14, 0, dp14, 0);
        bottomStrip.setGravity(Gravity.CENTER_VERTICAL);
        bottomStrip.setBackgroundColor(C_CARD_TOP);

        LinearLayout getkeyArea = makeHRow(context, 0, -2);
        getkeyArea.setGravity(Gravity.CENTER_VERTICAL);
        getkeyArea.setLayoutParams(new LinearLayout.LayoutParams(0, -2, 1f));

        TextView gkLbl = makeLabel(context, "BUY KEY", 8, C_TEXT_MUTED);
        gkLbl.setLetterSpacing(0.15f);
        LinearLayout.LayoutParams gkLP = new LinearLayout.LayoutParams(-2, -2);
        gkLP.setMargins(0, 0, Utils.dp(context, 6), 0);
        gkLbl.setLayoutParams(gkLP);

        TextView gkVal = makeLabel(context, "@Toslim_Ahmed98", 11, C_RED_BRIGHT);
        gkVal.setLetterSpacing(0.08f);
        applyMonoBold(gkVal);

        getkeyArea.addView(gkLbl);
        getkeyArea.addView(gkVal);

        TextView buildTag = makeLabel(context, "v2.0", 8, C_TEXT_DIM);
        buildTag.setLetterSpacing(0.1f);

        bottomStrip.addView(getkeyArea);
        bottomStrip.addView(buildTag);
        card.addView(bottomStrip);

        // ── ASSEMBLE ──────────────────────────────────────────────────────────
        cardWrapper.addView(card);
        root.addView(cardWrapper);
        root.addView(infoBoxContainer);

        TextView footer = makeLabel(context, "COPYRIGHT © @Toslim_Ahmed98", 8, C_TEXT_DIM);
        footer.setGravity(Gravity.CENTER);
        LinearLayout.LayoutParams fp = new LinearLayout.LayoutParams(-1, -2);
        fp.setMargins(0, dp12, 0, 0);
        footer.setLayoutParams(fp);
        footer.setLetterSpacing(0.15f);
        root.addView(footer);

        container.addView(root);

        // ── PROGRESS OVERLAY ──────────────────────────────────────────────────
        progressOverlay = new FrameLayout(context);
        progressOverlay.setLayoutParams(new FrameLayout.LayoutParams(-1, -1));
        progressOverlay.setBackgroundColor(0xCC0A0808);
        progressOverlay.setVisibility(View.GONE);
        progressOverlay.setClickable(true);

        progressBar = new ProgressBar(context, null,
                android.R.attr.progressBarStyleLarge);
        progressBar.getIndeterminateDrawable().setColorFilter(
                C_RED, android.graphics.PorterDuff.Mode.SRC_IN);

        FrameLayout.LayoutParams pbfp =
                new FrameLayout.LayoutParams(Utils.dp(context, 48), Utils.dp(context, 48));
        pbfp.gravity = Gravity.CENTER;
        progressBar.setLayoutParams(pbfp);
        progressOverlay.addView(progressBar);
        container.addView(progressOverlay);
    }

    // ── Static helpers ────────────────────────────────────────────────────────

    public static void showProgressBar(boolean show) {
        if (progressOverlay != null)
            progressOverlay.setVisibility(show ? View.VISIBLE : View.GONE);
        if (loginButton != null)
            loginButton.setEnabled(!show);
    }

    public static void ShowInfoBox(Context context, String message, String level) {
        if (infoBoxContainer == null || infoBoxText == null
                || gradientDrawable_infoBox == null) return;
        applyBoxStyle(level);
        infoBoxText.setText(message);
        infoBoxContainer.setVisibility(View.VISIBLE);
        new Handler().postDelayed(new Runnable() {
            @Override public void run() {
                if (infoBoxContainer != null)
                    infoBoxContainer.setVisibility(View.GONE);
            }
        }, 3000);
    }

    public static void ShowInfoBox2(Context context, String message, String level) {
        if (infoBoxContainer == null || infoBoxText == null
                || gradientDrawable_infoBox == null) return;
        applyBoxStyle(level);
        infoBoxText.setText(message);
        infoBoxContainer.setVisibility(View.VISIBLE);
        new Handler().postDelayed(new Runnable() {
            @Override public void run() {
                if (infoBoxContainer != null)
                    infoBoxContainer.setVisibility(View.GONE);
            }
        }, 90000);
    }

    private static void applyBoxStyle(String level) {
        int bg, fg;
        switch (level) {
            case "Error":   bg = 0xFF2A0000; fg = 0xFFFF6060; break;
            case "Info":    bg = 0xFF1A0A0A; fg = 0xFFFF2D2D; break;
            case "Warning": bg = 0xFF2A1A00; fg = 0xFFFFB040; break;
            case "Success": bg = 0xFF0A1A0A; fg = 0xFF00FF88; break;
            default:        bg = 0xFF1A0A0A; fg = 0xFFFF2D2D; break;
        }
        gradientDrawable_infoBox.setColor(bg);
        infoBoxText.setTextColor(fg);
    }

    public void init(Context mContext, String titulo, String nome,
                     String dialogoCima, String dialogoBaixo,
                     String vendedores, String namemod) {}

    // ── View factory helpers ──────────────────────────────────────────────────

    private static LinearLayout makeHRow(Context ctx, int w, int h) {
        LinearLayout ll = new LinearLayout(ctx);
        ll.setLayoutParams(new LinearLayout.LayoutParams(w, h));
        ll.setOrientation(LinearLayout.HORIZONTAL);
        ll.setGravity(Gravity.CENTER_VERTICAL);
        return ll;
    }

    private static TextView makeLabel(Context ctx, String text, float sp, int color) {
        TextView tv = new TextView(ctx);
        tv.setText(text);
        tv.setTextSize(sp);
        tv.setTextColor(color);
        return tv;
    }

    private static View makeLine(Context ctx, int w, int h, int color) {
        View v = new View(ctx);
        v.setLayoutParams(new LinearLayout.LayoutParams(w, h));
        v.setBackgroundColor(color);
        return v;
    }

    private static void applyBoldCondensed(TextView tv) {
        try { tv.setTypeface(Typeface.create("sans-serif-condensed", Typeface.BOLD)); }
        catch (Exception ignored) {}
    }

    private static void applyMonoBold(TextView tv) {
        try { tv.setTypeface(Typeface.create("monospace", Typeface.BOLD)); }
        catch (Exception ignored) {}
    }
}