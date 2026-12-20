// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.

package org.emulator.calculator;

import android.graphics.Bitmap;

/** The native printer picture (cpp/printer/jni.cpp). UI thread only. */
final class PrinterRenderer {
    static {
        System.loadLibrary("emuplus_printer");
    }

    private PrinterRenderer() {
    }

    static native long create(byte[] body, byte[] head);
    static native void destroy(long handle);
    static native void ink(long handle, Bitmap paper, int fromRow, int toRow);
    static native boolean tick(long handle, double ms, int row, int column, boolean reset);
    static native int[] paint(long handle, Bitmap target, boolean on, double switchPosition, int scroll);
}
