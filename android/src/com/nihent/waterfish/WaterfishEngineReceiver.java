package com.nihent.waterfish;

import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;

/**
 * Discovery receiver for Open Exchange (OEX) compatible Android chess GUIs
 * such as DroidFish, Chess for Android, Chessis, and Acid Ape Chess.
 */
public class WaterfishEngineReceiver extends BroadcastReceiver {
    @Override
    public void onReceive(Context context, Intent intent) {
        // Presence of this receiver + intent filter enables OEX discovery.
    }
}
