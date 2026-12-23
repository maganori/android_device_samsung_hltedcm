package com.sec.android.emergencymode;

import java.security.Provider;

/**
 * Minimal replacement for the old Android "Crypto" JCA provider,
 * removed from Android long before LineageOS 18.1.  The one-seg app
 * derives its capture-file AES key with
 * SecureRandom.getInstance("SHA1PRNG", "Crypto") seeded from device
 * identifiers; without a provider of that name the save path dies
 * with NoSuchProviderException (and then a NullPointerException on
 * the un-generated key).  Only SHA1PRNG is provided, with a
 * deterministic seed-to-output mapping so encrypt (capture save)
 * and decrypt (TV file view) derive the same key from the same
 * seed on this ROM.
 */
public final class CryptoProvider extends Provider {
    public CryptoProvider() {
        super("Crypto", 1.0,
                "SC-01F one-seg compatibility provider (SHA1PRNG only)");
        put("SecureRandom.SHA1PRNG",
                "com.sec.android.emergencymode.Sha1PrngSecureRandomSpi");
    }
}
