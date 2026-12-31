package com.nihent.waterfish;

import android.app.Activity;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.os.Build;
import android.os.Bundle;
import android.view.Gravity;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import java.io.File;

/**
 * Minimal launcher screen showing installation status and instructions for
 * loading WATERFISH inside Android chess GUIs (just like Stockfish OEX).
 */
public class MainActivity extends Activity {
    private int dp(int value) {
        float density = getResources().getDisplayMetrics().density;
        return Math.round(value * density);
    }

    private TextView label(String text, float sizeSp, int color, boolean bold, boolean mono) {
        TextView tv = new TextView(this);
        tv.setText(text);
        tv.setTextSize(sizeSp);
        tv.setTextColor(color);
        if (mono) {
            tv.setTypeface(Typeface.MONOSPACE, bold ? Typeface.BOLD : Typeface.NORMAL);
        } else {
            tv.setTypeface(Typeface.SANS_SERIF, bold ? Typeface.BOLD : Typeface.NORMAL);
        }
        return tv;
    }

    private LinearLayout card() {
        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setPadding(dp(16), dp(14), dp(16), dp(14));
        GradientDrawable bg = new GradientDrawable();
        bg.setColor(Color.parseColor("#10131A"));
        bg.setCornerRadius(dp(12));
        bg.setStroke(dp(1), Color.parseColor("#232A38"));
        box.setBackground(bg);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT);
        lp.bottomMargin = dp(12);
        box.setLayoutParams(lp);
        return box;
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        File engineBin = new File(getApplicationInfo().nativeLibraryDir, "libwaterfish.so");
        boolean ready = engineBin.exists();

        ScrollView scroll = new ScrollView(this);
        scroll.setBackgroundColor(Color.parseColor("#090B0F"));

        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setPadding(dp(20), dp(36), dp(20), dp(28));
        scroll.addView(root);

        TextView title = label("WATERFISH", 26f, Color.WHITE, true, true);
        title.setLetterSpacing(0.14f);
        root.addView(title);

        TextView sub = label("Independent C++20 UCI Chess Engine for Android", 14f, Color.parseColor("#9CA3AF"), false, false);
        LinearLayout.LayoutParams subLp = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT);
        subLp.topMargin = dp(4);
        subLp.bottomMargin = dp(20);
        sub.setLayoutParams(subLp);
        root.addView(sub);

        LinearLayout statusCard = card();
        statusCard.addView(label("ENGINE STATUS", 11f, Color.parseColor("#60A5FA"), true, true));
        TextView status = label(
                ready ? "Ready — UCI binary installed (" + Build.SUPPORTED_ABIS[0] + ")" : "Binary missing for this device ABI",
                14f,
                ready ? Color.parseColor("#34D399") : Color.parseColor("#F87171"),
                true,
                false);
        status.setPadding(0, dp(6), 0, dp(4));
        statusCard.addView(status);
        statusCard.addView(label("Path: " + engineBin.getAbsolutePath(), 11f, Color.parseColor("#94A3B8"), false, true));
        statusCard.addView(label("Protocol: Full UCI · Open Exchange (OEX)", 11f, Color.parseColor("#94A3B8"), false, true));
        root.addView(statusCard);

        LinearLayout howCard = card();
        howCard.addView(label("HOW TO PLAY (JUST LIKE STOCKFISH)", 11f, Color.parseColor("#60A5FA"), true, true));
        TextView steps = label(
                "1. Install any OEX / UCI chess app on Android:\n"
                        + "   • DroidFish Chess\n"
                        + "   • Chess for Android\n"
                        + "   • Chessis / Acid Ape Chess\n\n"
                        + "2. Open the app → Manage Chess Engines → Select Engine.\n\n"
                        + "3. Choose \"WATERFISH\" from the installed Open Exchange engine list and start playing!",
                13.5f,
                Color.parseColor("#E4E4E7"),
                false,
                false);
        steps.setPadding(0, dp(8), 0, 0);
        steps.setLineSpacing(dp(2), 1.0f);
        howCard.addView(steps);
        root.addView(howCard);

        TextView footer = label(
                "Copyright © 2026 Made and developed by Nihent • India\nAll Rights Reserved",
                11.5f,
                Color.parseColor("#71717A"),
                false,
                false);
        footer.setGravity(Gravity.CENTER_HORIZONTAL);
        footer.setPadding(0, dp(16), 0, 0);
        root.addView(footer);

        setContentView(scroll);
    }
}
