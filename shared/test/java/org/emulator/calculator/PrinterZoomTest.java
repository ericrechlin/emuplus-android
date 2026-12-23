package org.emulator.calculator;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import org.junit.Test;

/** The pan and zoom of the printer's picture: the calculator's limits, and nothing pulled away from the edges. */
public class PrinterZoomTest {
    private static PrinterZoom phone() {
        PrinterZoom zoom = new PrinterZoom();
        zoom.reset(1080, 2000, 800, 1644);
        return zoom;
    }

    private static void normal(PrinterZoom zoom) {
        assertFalse(zoom.isZoomed());
        assertEquals(140, zoom.getLeft(), 0);
        assertEquals(178, zoom.getTop(), 0);
        assertEquals(800, zoom.getWidth(), 0);
        assertEquals(1644, zoom.getHeight(), 0);
    }

    @Test public void normalSizeIsCenteredAndDoesNotMove() {
        PrinterZoom zoom = phone();
        normal(zoom);
        assertEquals("nothing to move: all of it is left over", 50, zoom.pan(30, 50), 0);
        normal(zoom);
        zoom.zoom(0.5f, 10, 10);
        normal(zoom);
    }

    @Test public void theCenterIsTheCalculatorsWhereThereIsRoom() {
        PrinterZoom zoom = phone();
        zoom.setCenter(900);
        assertEquals(78, zoom.getTop(), 0);
        zoom.setCenter(100);
        assertEquals("not above the view", 0, zoom.getTop(), 0);
        zoom.setCenter(5000);
        assertEquals("not below it", 356, zoom.getTop(), 0);
    }

    @Test public void thePointBetweenTheFingersStays() {
        PrinterZoom zoom = phone();
        float x = 600, y = 900, ofX = (x - zoom.getLeft()) / zoom.getWidth(), ofY = (y - zoom.getTop()) / zoom.getHeight();
        zoom.zoom(3, x, y);
        assertEquals(3, zoom.getZoom(), 0);
        assertEquals(ofX, (x - zoom.getLeft()) / zoom.getWidth(), 1e-4);
        assertEquals(ofY, (y - zoom.getTop()) / zoom.getHeight(), 1e-4);
    }

    @Test public void eightTimesIsTheMostAndPinchingInComesBack() {
        PrinterZoom zoom = phone();
        for (int i = 0; i < 20; i++) zoom.zoom(1.5f, 1000, 1900);
        assertEquals(8, zoom.getZoom(), 0);
        for (int i = 0; i < 20; i++) zoom.zoom(0.7f, 200, 300);
        normal(zoom);
    }

    @Test public void aZoomedPictureMovesToItsEdgesAndNoFarther() {
        PrinterZoom zoom = phone();
        zoom.zoom(2, 540, 1000);
        assertEquals("inside the limits all of it is used", 0, zoom.pan(-10, -20), 1e-3);
        zoom.pan(-9999, -9999);
        assertEquals(1080 - 1600, zoom.getLeft(), 0);
        assertEquals(2000 - 3288, zoom.getTop(), 0);
        assertEquals("what the top edge leaves over", 100, zoom.pan(9999, 1388), 1e-3);
        assertEquals(0, zoom.getLeft(), 0);
        assertEquals(0, zoom.getTop(), 0);
        zoom.normal();
        normal(zoom);
        assertTrue(zoom.getZoom() == 1);
    }
}
