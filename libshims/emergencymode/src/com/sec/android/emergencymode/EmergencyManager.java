package com.sec.android.emergencymode;

import android.content.Context;

import java.security.Security;

/**
 * Stub for Samsung's EmergencyManager, absent on LineageOS.
 * The one-seg app (com.samsung.sec.mtv) calls isEmergencyMode()
 * while building its options menu (G-guide item enablement);
 * without this class the menu crashes with NoClassDefFoundError.
 * Emergency mode does not exist on this ROM, so always report off.
 *
 * The menu build is also the earliest mtv code path that runs
 * before both capture-save and TV-file decrypt, so it doubles as
 * the registration point for the replacement "Crypto" JCA
 * provider (see CryptoProvider): mtv asks for
 * SecureRandom.getInstance("SHA1PRNG", "Crypto"), a provider that
 * no longer exists on Android 11, and registration must happen in
 * the mtv process before that call.  Registration is idempotent
 * and failure-isolated so it can never break the menu.
 */
public class EmergencyManager {
    static {
        ensureCryptoProvider();
    }

    private static void ensureCryptoProvider() {
        try {
            if (Security.getProvider("Crypto") == null) {
                Security.addProvider(new CryptoProvider());
            }
        } catch (Throwable ignored) {
            // Never let provider registration break the menu.
        }
    }

    public static boolean isEmergencyMode(Context context) {
        ensureCryptoProvider();
        return false;
    }
}
