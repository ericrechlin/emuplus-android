// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License along
// with this program; if not, write to the Free Software Foundation, Inc.,
// 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.

package org.emulator.calculator;

/** Makes a picture smaller: every point of the small picture is the average of all points it covers, so no thin line is skipped. */
public final class AreaAverage {
    private AreaAverage() { }

    /** ARGB points, not premultiplied, as Bitmap.getPixels() gives them. The result is toWidth x toHeight, not larger than the source. */
    public static int[] reduce(int[] source, int width, int height, int toWidth, int toHeight) {
        if (toWidth < 1 || toHeight < 1 || toWidth > width || toHeight > height || source.length < width * height)
            throw new IllegalArgumentException(width + "x" + height + " to " + toWidth + "x" + toHeight);
        int[] result = new int[toWidth * toHeight];
        double stepX = (double) width / toWidth, stepY = (double) height / toHeight;
        // the columns one point covers: a part of the first, whole ones, a part of the last
        int[] first = new int[toWidth], last = new int[toWidth];
        float[] firstPart = new float[toWidth], lastPart = new float[toWidth];
        for (int x = 0; x < toWidth; x++) {
            double left = x * stepX, right = Math.min(width, (x + 1) * stepX);
            first[x] = (int) left;
            last[x] = Math.min(width - 1, (int) right);
            firstPart[x] = (float) (first[x] + 1 - left);
            lastPart[x] = last[x] == first[x] ? 0 : (float) (right - last[x]);
            if (last[x] == first[x]) firstPart[x] = (float) (right - left);
        }
        double[] sum = new double[4 * toWidth];
        for (int y = 0; y < toHeight; y++) {
            java.util.Arrays.fill(sum, 0);
            double top = y * stepY, bottom = Math.min(height, (y + 1) * stepY);
            for (int row = (int) top; row < bottom; row++) {
                double high = Math.min(bottom, row + 1) - Math.max(top, row);
                if (high <= 0) continue;
                int start = row * width;
                for (int x = 0; x < toWidth; x++) {
                    long alpha = 0, red = 0, green = 0, blue = 0;
                    for (int at = start + first[x] + 1, end = start + last[x]; at < end; at++) {
                        int color = source[at], a = color >>> 24;
                        alpha += a;
                        red += a * (color >> 16 & 255);
                        green += a * (color >> 8 & 255);
                        blue += a * (color & 255);
                    }
                    int one = source[start + first[x]], other = source[start + last[x]];
                    float oneAlpha = firstPart[x] * (one >>> 24), otherAlpha = lastPart[x] * (other >>> 24);
                    sum[4 * x] += high * (alpha + oneAlpha + otherAlpha);
                    sum[4 * x + 1] += high * (red + oneAlpha * (one >> 16 & 255) + otherAlpha * (other >> 16 & 255));
                    sum[4 * x + 2] += high * (green + oneAlpha * (one >> 8 & 255) + otherAlpha * (other >> 8 & 255));
                    sum[4 * x + 3] += high * (blue + oneAlpha * (one & 255) + otherAlpha * (other & 255));
                }
            }
            for (int x = 0; x < toWidth; x++) {
                double alpha = sum[4 * x];
                if (alpha <= 0) continue;
                result[y * toWidth + x] = part(alpha / (stepX * stepY)) << 24 | part(sum[4 * x + 1] / alpha) << 16
                        | part(sum[4 * x + 2] / alpha) << 8 | part(sum[4 * x + 3] / alpha);
            }
        }
        return result;
    }

    private static int part(double value) {
        return Math.min(255, (int) (value + 0.5));
    }
}
