package com.bluesync.service;

import android.app.Activity;
import android.content.SharedPreferences;
import android.os.AsyncTask;
import android.provider.Settings;
import java.lang.ref.WeakReference;

public class Auth extends AsyncTask<String, Void, String> {

    // ── TEST LOGIN ───────────────────────────────────────────────────────────
    // true  : any key + password logs in locally. No request is sent anywhere,
    //         so the app can be tested without the licence server.
    // false : real verification through nativeLogin() (C++). The endpoint,
    //         public key and payload are in Client.cpp / nativeLogin, and the
    //         plain URL also in the native Auth_URL method.
    // Flip this to false once the server is ready.
    public static final boolean TEST_LOGIN = true;

    private static final String TEST_SUCCESS = "Login Success (TEST MODE)";
    private static final String TEST_EXPIRY  = "UNLIMITED (TEST MODE)";
    // ─────────────────────────────────────────────────────────────────────────

    private final WeakReference<Activity> activityRef;

    // This method is implemented in your client.cpp
    public native String nativeLogin(String key, String password, String hwid);
    public native String getExpiryDate();

    public Auth(Activity activity) {
        this.activityRef = new WeakReference<>(activity);
    }

    @Override
    protected void onPreExecute() {
        // Ensure the progress bar is visible before starting
        LoginActivity.showProgressBar(true);
    }

    @Override
    protected String doInBackground(String... params) {
        Activity activity = activityRef.get();
        if (activity == null) return "Context Error";

        // Testing build: accept whatever was typed, skip HWID and the network.
        if (TEST_LOGIN) {
            return TEST_SUCCESS;
        }

        // params[0] is the username/key, params[1] is the password
        String userKey = params[0];
        String userPass = params.length > 1 ? params[1] : userKey;

        // Generate HWID using Android ID
        String hwid = Settings.Secure.getString(
                activity.getContentResolver(), 
                Settings.Secure.ANDROID_ID
        );

        // Call the C++ nativeLogin function and return the server's response string
        try {
            return nativeLogin(userKey, userPass, hwid);
        } catch (UnsatisfiedLinkError e) {
            return "Library not loaded: " + e.getMessage();
        }
    }

    @Override
    protected void onPostExecute(String result) {
        Activity activity = activityRef.get();
        LoginActivity.showProgressBar(false);

        if (activity == null || result == null) return;

        // The C++ side returns the 'message' field from your PHP.
        // If the PHP returns "Login Success", we proceed.
        if (result.contains("Login Success")) {
            LoginActivity.ShowInfoBox(activity, result, "Success");

            // Get expiry date from native (fixed string while TEST_LOGIN is on)
            String expiryDate = TEST_LOGIN ? TEST_EXPIRY : getExpiryDate();

            // Store login details for Settings panel
            SharedPreferences prefs = activity.getSharedPreferences("LoginPrefs", Activity.MODE_PRIVATE);
            SharedPreferences.Editor editor = prefs.edit();
            editor.putBoolean("logged_in", true);
            editor.putLong("login_time", System.currentTimeMillis());
            editor.putString("login_status", "Active");
            editor.putString("server_msg", result);
            editor.putString("expiry_date", expiryDate);
            editor.apply();

            // Proceed to the next screen or initialize the menu
            new Initialize(activity);
        } else {
            // Show the error message returned from the server (e.g., "User Doesnt Exist")
            LoginActivity.ShowInfoBox(activity, result, "Error");
        }
    }
}
