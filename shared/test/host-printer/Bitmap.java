// Host stand-in for the printer's fixed-size sheet of paper.
package android.graphics;

public final class Bitmap {
    public enum Config { ARGB_8888 }

    private final int width, height;
    public int lastRow;

    private Bitmap(int width, int height) {
        this.width = width;
        this.height = height;
    }

    public static Bitmap createBitmap(int width, int height, Config config) {
        return new Bitmap(width, height);
    }

    public void eraseColor(int color) {
        lastRow = -1;
    }

    public void setPixel(int x, int y, int color) {
        if (color != 0xff000000) throw new AssertionError("Ink must be opaque black on white paper");
        if (x < 0 || x >= width || y < 0 || y >= height)
            throw new AssertionError("Printed outside paper at " + x + ", " + y);
        lastRow = Math.max(lastRow, y);
    }

    public int getHeight() {
        return height;
    }
}
