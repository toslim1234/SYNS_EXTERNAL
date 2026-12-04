package com.bluesync.service;

import android.Manifest;
import android.app.Activity;
import android.app.AlertDialog;
import android.content.DialogInterface;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.graphics.Color;
import android.graphics.drawable.GradientDrawable;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.provider.Settings;
import android.text.Html;
import android.text.method.LinkMovementMethod;
import android.util.DisplayMetrics;
import android.view.Gravity;
import android.view.Window;
import android.view.WindowManager;
import android.widget.TextView;

import androidx.core.app.ActivityCompat;
import androidx.core.content.ContextCompat;

import org.jetbrains.annotations.Nullable;

public class MainActivity extends Activity {

    private static final int REQUEST_CODE_WIFI_PERMISSION = 1001;
    private static final int REQUEST_CODE_STORAGE_PERMISSION = 1002;
    private static final int REQUEST_CODE_LOCATION_PERMISSION = 1003;
    private static final int REQUEST_CODE_OVERLAY_PERMISSION = 1234;

    // Native method - gets dialog data from native code
    public native void showNativeAlertDialog();

    static {
        System.loadLibrary("sysinfo");
    }

    @Override
    protected void onCreate(@Nullable Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        
        // Show dialog from native code
        showNativeAlertDialog();
        
        // Then proceed with other operations
        checkPermissions();
        if (Build.VERSION.SDK_INT >= 23 && !Settings.canDrawOverlays(this)) {
            StringBuilder stringBuilder = new StringBuilder();
            stringBuilder.append("package:");
            stringBuilder.append(getPackageName());
            startActivityForResult(new Intent("android.settings.action.MANAGE_OVERLAY_PERMISSION", Uri.parse(stringBuilder.toString())), 2002);
        }

        new LoginActivity(MainActivity.this);
    }

    // Method called from C++ to show the dialog
    public void displayNativeDialog(final String title, final String message, 
                                   final String telegramLink, final String positiveBtn, 
                                   final String negativeBtn, final String borderColor,
                                   final String bgColor, final float bgAlpha) {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                AlertDialog.Builder builder = new AlertDialog.Builder(MainActivity.this);
                builder.setCancelable(false);
                builder.setTitle(title);
                builder.setMessage(Html.fromHtml(message));

                // OK Button
                builder.setPositiveButton(positiveBtn, new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface dialog, int which) {
                        dialog.dismiss();
                    }
                });

                // Telegram Button
                if (negativeBtn != null && !negativeBtn.isEmpty() && 
                    telegramLink != null && !telegramLink.isEmpty()) {
                    builder.setNegativeButton(negativeBtn, new DialogInterface.OnClickListener() {
                        @Override
                        public void onClick(DialogInterface dialog, int which) {
                            openTelegramGroup(telegramLink);
                            dialog.dismiss();
                        }
                    });
                }

                AlertDialog dialog = builder.create();
                dialog.show();
                
                // Set proper dialog size
                Window window = dialog.getWindow();
                if (window != null) {
                    WindowManager.LayoutParams layoutParams = window.getAttributes();
                    
                    // Get screen dimensions
                    DisplayMetrics displayMetrics = new DisplayMetrics();
                    getWindowManager().getDefaultDisplay().getMetrics(displayMetrics);
                    int screenWidth = displayMetrics.widthPixels;
                    
                    // Set reasonable size (80% width, wrap content height)
                    layoutParams.width = (int)(screenWidth * 0.80);
                    layoutParams.height = WindowManager.LayoutParams.WRAP_CONTENT;
                    layoutParams.gravity = Gravity.CENTER;
                    window.setAttributes(layoutParams);
                }

                // Make links clickable
                TextView messageText = (TextView) dialog.findViewById(android.R.id.message);
                if (messageText != null) {
                    messageText.setMovementMethod(LinkMovementMethod.getInstance());
                    messageText.setTextSize(14); // Nice readable size
                }

                // Custom dialog styling
                styleDialog(dialog, borderColor, bgColor, bgAlpha);
            }
        });
    }

    private void openTelegramGroup(String telegramLink) {
        try {
            Intent intent = new Intent(Intent.ACTION_VIEW);
            intent.setData(Uri.parse(telegramLink));
            intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            startActivity(Intent.createChooser(intent, "Open with"));
        } catch (Exception e) {
            e.printStackTrace();
        }
    }

    private void styleDialog(AlertDialog dialog, String borderColorHex, String bgColorHex, float bgAlpha) {
        GradientDrawable bg = new GradientDrawable();
        bg.setShape(GradientDrawable.RECTANGLE);
        bg.setCornerRadius(dpToPx(12));
        bg.setStroke(dpToPx(2), Color.parseColor(borderColorHex));
        bg.setColor(adjustAlpha(Color.parseColor(bgColorHex), bgAlpha));

        if (dialog.getWindow() != null) {
            dialog.getWindow().setBackgroundDrawable(bg);
        }
    }

    private int dpToPx(int dp) {
        return (int) (dp * getResources().getDisplayMetrics().density + 0.5f);
    }

    private int adjustAlpha(int color, float factor) {
        int alpha = Math.round(Color.alpha(color) * factor);
        int red = Color.red(color);
        int green = Color.green(color);
        int blue = Color.blue(color);
        return Color.argb(alpha, red, green, blue);
    }

    // ... [Keep your existing permission methods unchanged] ...
    // Permission methods remain unchanged
    private void checkPermissions() {
        if (ContextCompat.checkSelfPermission(this, Manifest.permission.ACCESS_FINE_LOCATION)
                != PackageManager.PERMISSION_GRANTED) {
            ActivityCompat.requestPermissions(this,
                    new String[]{Manifest.permission.ACCESS_FINE_LOCATION}, REQUEST_CODE_LOCATION_PERMISSION);
        }

        if (ContextCompat.checkSelfPermission(this, Manifest.permission.READ_EXTERNAL_STORAGE)
                != PackageManager.PERMISSION_GRANTED) {
            ActivityCompat.requestPermissions(this,
                    new String[]{Manifest.permission.READ_EXTERNAL_STORAGE}, REQUEST_CODE_STORAGE_PERMISSION);
        }

        if (ContextCompat.checkSelfPermission(this, Manifest.permission.ACCESS_WIFI_STATE)
                != PackageManager.PERMISSION_GRANTED) {
            ActivityCompat.requestPermissions(this,
                    new String[]{Manifest.permission.ACCESS_WIFI_STATE}, REQUEST_CODE_WIFI_PERMISSION);
        }
    }

    @Override
    public void onRequestPermissionsResult(int requestCode, String[] permissions, int[] grantResults) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults);
        // Handle permission results if needed
    }
}