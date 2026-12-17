package org.emulator.calculator;

import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Rect;
import android.graphics.RectF;

/**
 * The strips beside an LCD that Fill Screen keeps in proportion (Stretch LCD Pixels off).
 *
 * <p>Fill Screen stretches the faceplate to the view, so the window of the LCD is stretched too,
 * but the LCD's dots keep their proportions and leave strips in the window: above and below the
 * dots when the view is taller than the faceplate, beside them when it is wider. The strips get
 * the LCD's own background as it is shown, column by column: a faceplate's LCD is often shaded
 * across, as the Adaptive faces' are, and no single color matches it.
 *
 * <p>The background of a column is its brightest pixel: lit dots are darker than the glass, and
 * no column of an LCD is lit from top to bottom.
 *
 * <p>The background covers the whole window and one pixel of the view beyond its edges, and the
 * LCD is drawn over it. The stretched dots under the window then show nowhere, not even in a
 * pixel that the edge of the window only partly covers.
 */
public final class LcdLetterbox {

	private int[] pixels = new int[0];
	private int[] line = new int[0];
	// A canvas keeps a reference to a bitmap it draws and reads its pixels when the frame is
	// rendered; the next change of the bitmap is for the next frame.
	private Bitmap background;
	private final Paint paint = new Paint(Paint.FILTER_BITMAP_FLAG);
	private final RectF part = new RectF();

	/**
	 * Draws the background of the LCD's window, before the LCD is drawn over it in proportion.
	 *
	 * @param canvas the canvas, in the coordinates of {@code screen}
	 * @param screen the faceplate with its LCD, as the native side drew it
	 * @param lcd where the LCD is in {@code screen}, and its window in {@code canvas}
	 * @param shown where the LCD is drawn in proportion, inside {@code lcd}
	 * @param scaleX pixels of the view per pixel of {@code screen}, across
	 * @param scaleY pixels of the view per pixel of {@code screen}, down
	 */
	public void draw(Canvas canvas, Bitmap screen, Rect lcd, RectF shown, float scaleX, float scaleY) {
		int w = lcd.width(), h = lcd.height();
		if (w <= 0 || h <= 0 || !hasStrips(w, h, shown.width(), shown.height())) return;
		if (pixels.length < w * h) pixels = new int[w * h];
		screen.getPixels(pixels, 0, w, lcd.left, lcd.top, w, h);
		if (line.length < w) line = new int[w];
		columns(pixels, w, h, line);
		if (background == null || background.getWidth() != w)
			background = Bitmap.createBitmap(w, 1, Bitmap.Config.ARGB_8888);
		background.setPixels(line, 0, w, 0, 0, w, 1);
		float[] edges = window(lcd.left, lcd.top, lcd.right, lcd.bottom, scaleX, scaleY);
		part.set(edges[0], edges[1], edges[2], edges[3]);
		canvas.drawBitmap(background, null, part, paint);
	}

	/** The LCD, {@code shownW} x {@code shownH}, does not fill its {@code w} x {@code h} window. */
	static boolean hasStrips(int w, int h, float shownW, float shownH) {
		return shownW < w - 0.5f || shownH < h - 0.5f;
	}

	/** The window of the LCD and one pixel of the view around it: left, top, right, bottom. */
	static float[] window(float left, float top, float right, float bottom, float scaleX, float scaleY) {
		float x = scaleX > 0 ? 1 / scaleX : 0, y = scaleY > 0 ? 1 / scaleY : 0;
		return new float[] {left - x, top - y, right + x, bottom + y};
	}

	/** Brightness, for comparing pixels: 2R + 5G + B. */
	static int brightness(int argb) {
		return ((argb >> 16) & 0xFF) * 2 + ((argb >> 8) & 0xFF) * 5 + (argb & 0xFF);
	}

	/** The background of each column of a {@code w} x {@code h} image, opaque, into {@code out[0..w)}. */
	static void columns(int[] pixels, int w, int h, int[] out) {
		for (int x = 0; x < w; x++) {
			int best = pixels[x];
			for (int y = 1; y < h; y++) {
				int p = pixels[y * w + x];
				if (brightness(p) > brightness(best)) best = p;
			}
			out[x] = best | 0xFF000000;
		}
	}
}
