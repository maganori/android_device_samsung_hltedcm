package com.sec.android.emergencymode;

import java.io.FileInputStream;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.security.SecureRandomSpi;

/**
 * Deterministic SHA1PRNG-style SecureRandomSpi.
 *
 * engineSetSeed() before any output fully determines the output
 * stream (state = SHA-1(seed), blocks are SHA-1(state || counter),
 * state advances to each emitted block).  That determinism is the
 * whole point: com.samsung.sec.mtv seeds with device identifiers
 * and expects the same AES key at capture-save and at TV-file
 * decrypt time.  If output is requested before any seed is set,
 * seed once from /dev/urandom (falling back to time) so the
 * generator is not predictable in that case; a later explicit
 * engineSetSeed() then supplements rather than resets, matching
 * SecureRandom.setSeed() semantics.
 */
public final class Sha1PrngSecureRandomSpi extends SecureRandomSpi {
    private byte[] state;
    private byte[] block;
    private int blockPos;
    private long counter;

    public Sha1PrngSecureRandomSpi() {
    }

    private static byte[] sha1(byte[]... parts) {
        try {
            MessageDigest md = MessageDigest.getInstance("SHA-1");
            for (byte[] part : parts) {
                if (part != null) {
                    md.update(part);
                }
            }
            return md.digest();
        } catch (NoSuchAlgorithmException e) {
            // SHA-1 is mandatory on Android; treat as fatal.
            throw new IllegalStateException("SHA-1 unavailable", e);
        }
    }

    @Override
    protected synchronized void engineSetSeed(byte[] seed) {
        if (seed == null || seed.length == 0) {
            return;
        }
        if (state == null) {
            state = sha1(seed);
        } else {
            state = sha1(state, seed);
        }
        block = null;
        blockPos = 0;
        counter = 0;
    }

    private void selfSeedIfNeeded() {
        if (state != null) {
            return;
        }
        byte[] seed = new byte[32];
        boolean filled = false;
        FileInputStream in = null;
        try {
            in = new FileInputStream("/dev/urandom");
            int off = 0;
            while (off < seed.length) {
                int n = in.read(seed, off, seed.length - off);
                if (n <= 0) {
                    break;
                }
                off += n;
            }
            filled = (off == seed.length);
        } catch (Exception ignored) {
            filled = false;
        } finally {
            if (in != null) {
                try {
                    in.close();
                } catch (Exception ignored) {
                }
            }
        }
        if (!filled) {
            long t = System.nanoTime() ^ System.currentTimeMillis();
            for (int i = 0; i < seed.length; i++) {
                t = t * 6364136223846793005L + 1442695040888963407L;
                seed[i] = (byte) (t >>> 33);
            }
        }
        state = sha1(seed);
        block = null;
        blockPos = 0;
        counter = 0;
    }

    private void nextBlock() {
        byte[] ctr = new byte[8];
        long c = counter++;
        for (int i = 7; i >= 0; i--) {
            ctr[i] = (byte) c;
            c >>>= 8;
        }
        block = sha1(state, ctr);
        state = block;
        blockPos = 0;
    }

    @Override
    protected synchronized void engineNextBytes(byte[] bytes) {
        if (bytes == null) {
            return;
        }
        selfSeedIfNeeded();
        int off = 0;
        while (off < bytes.length) {
            if (block == null || blockPos >= block.length) {
                nextBlock();
            }
            int n = Math.min(block.length - blockPos, bytes.length - off);
            System.arraycopy(block, blockPos, bytes, off, n);
            blockPos += n;
            off += n;
        }
    }

    @Override
    protected byte[] engineGenerateSeed(int numBytes) {
        byte[] seed = new byte[numBytes];
        // Deliberately independent of the deterministic stream:
        // generateSeed is for seeding other generators.
        byte[] savedState;
        byte[] savedBlock;
        int savedPos;
        long savedCounter;
        synchronized (this) {
            savedState = state;
            savedBlock = block;
            savedPos = blockPos;
            savedCounter = counter;
            state = null;
            block = null;
            blockPos = 0;
            counter = 0;
        }
        try {
            engineNextBytes(seed);
        } finally {
            synchronized (this) {
                state = savedState;
                block = savedBlock;
                blockPos = savedPos;
                counter = savedCounter;
            }
        }
        return seed;
    }
}
