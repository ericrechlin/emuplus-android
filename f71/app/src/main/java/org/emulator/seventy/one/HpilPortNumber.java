package org.emulator.seventy.one;

/** Strict TCP endpoint validation, independent of Android and JNI. */
final class HpilPortNumber {
    private HpilPortNumber() {}

    /** Returns -1 unless text is an ASCII decimal port in 1..65535. */
    static int parse(String text) {
        if (text == null || text.isEmpty() || text.length() > 5) return -1;
        int value = 0;
        for (int i = 0; i < text.length(); i++) {
            char c = text.charAt(i);
            if (c < '0' || c > '9') return -1;
            value = value * 10 + c - '0';
        }
        return value >= 1 && value <= 65535 ? value : -1;
    }
}
