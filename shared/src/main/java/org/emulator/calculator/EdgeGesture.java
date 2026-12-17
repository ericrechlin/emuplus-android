// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.

package org.emulator.calculator;

import android.graphics.Rect;
import android.os.Build;
import android.view.View;

import androidx.core.view.ViewCompat;

import java.util.Collections;

/**
 * Keeps Android's Back gesture off the left screen edge, where the side menu opens, over the middle
 * of the screen. Android allows 200 dp of height per edge for this.
 */
public final class EdgeGesture {
    private EdgeGesture() {
    }

    public static void keepLeftEdgeForTheSideMenu(View root) {
        if (Build.VERSION.SDK_INT < 29)
            return;
        final float density = root.getResources().getDisplayMetrics().density;
        root.addOnLayoutChangeListener((v, l, t, r, b, ol, ot, or, ob) -> {
            int height = b - t;
            int strip = Math.min(height, (int) (200 * density));
            int top = (height - strip) / 2;
            ViewCompat.setSystemGestureExclusionRects(v,
                    Collections.singletonList(new Rect(0, top, (int) (40 * density), top + strip)));
        });
    }
}
