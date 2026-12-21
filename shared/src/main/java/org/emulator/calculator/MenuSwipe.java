// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.

package org.emulator.calculator;

import android.app.Activity;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewConfiguration;
import android.view.WindowInsets;

import androidx.core.view.GravityCompat;
import androidx.drawerlayout.widget.DrawerLayout;

/**
 * A swipe to the right that starts near the left edge opens the side menu, wherever the finger lands in
 * that strip and whatever is under it. The drawer's own edge is 20 dp wide and ends where the window begins; with
 * a camera on the left of a turned phone, or a panel on the left that takes the touch, a finger cannot always
 * start inside it. This takes the swipes the drawer did not: the strip is the width of the cutout plus 32 dp.
 */
public final class MenuSwipe {
    private static final int STRIP_DP = 32;

    /** The activity's own dispatching of a touch event. */
    public interface Dispatch {
        boolean dispatch(MotionEvent event);
    }

    private final Activity activity;
    private final DrawerLayout drawer;
    private final int slop;
    private float downX, downY;
    private boolean armed, swallowing;

    public MenuSwipe(Activity activity, DrawerLayout drawer) {
        this.activity = activity;
        this.drawer = drawer;
        slop = ViewConfiguration.get(activity).getScaledTouchSlop();
    }

    /** The width of the strip along the left edge from which a swipe opens the menu. */
    int strip() {
        float density = activity.getResources().getDisplayMetrics().density;
        int cutout = 0;
        WindowInsets insets = activity.getWindow().getDecorView().getRootWindowInsets();
        if (android.os.Build.VERSION.SDK_INT >= 28 && insets != null && insets.getDisplayCutout() != null) cutout = insets.getDisplayCutout().getSafeInsetLeft();
        return Math.round(STRIP_DP * density) + cutout;
    }

    /**
     * Call first from the activity's dispatchTouchEvent.
     *
     * @return true when the event is taken (the rest of the swipe, after the menu has been opened)
     */
    public boolean onTouch(MotionEvent event, Dispatch dispatch) {
        switch (event.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                swallowing = false;
                armed = !drawer.isDrawerVisible(GravityCompat.START) && event.getX() <= strip();
                downX = event.getX();
                downY = event.getY();
                return false;
            case MotionEvent.ACTION_MOVE:
                if (swallowing) return true;
                if (armed && event.getPointerCount() == 1) {
                    float dx = event.getX() - downX, dy = Math.abs(event.getY() - downY);
                    if (drawer.isDrawerVisible(GravityCompat.START)) {
                        armed = false;                  // the drawer took it
                    } else if (dx > 3 * slop && dy < dx) {
                        armed = false;
                        // what was under the finger is told the touch is over
                        MotionEvent cancel = MotionEvent.obtain(event);
                        cancel.setAction(MotionEvent.ACTION_CANCEL);
                        dispatch.dispatch(cancel);
                        cancel.recycle();
                        drawer.openDrawer(GravityCompat.START);
                        swallowing = true;
                        return true;
                    }
                }
                return false;
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_CANCEL:
                armed = false;
                boolean was = swallowing;
                swallowing = false;
                return was;
            default:
                return swallowing;
        }
    }
}
