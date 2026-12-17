package org.emulator.forty.two;

import java.util.List;
import org.junit.Test;

import static org.junit.Assert.*;

public class KmlRecoveryTest {
    @Test public void eachCompatibleFolderAndNameIsTriedOncePerOpen() {
        KMLScriptItem broken = new KMLScriptItem("same.kml", "content://custom", "Bad", "D");
        KMLScriptItem adaptive = new KMLScriptItem("same.kml", null, "Adaptive", "D");
        KMLScriptItem photo = new KMLScriptItem("same.kml", BundledSkins.PHOTO_FOLDER, "Photo", "D");
        KMLScriptItem alternate = new KMLScriptItem("other.kml", null, "Alternate", "D");
        List<KMLScriptItem> scripts = List.of(broken,
                new KMLScriptItem("wrong.kml", null, "Wrong model", "L"), adaptive,
                new KMLScriptItem("same.kml", "assets/calculators/", "Duplicate", "D"),
                alternate, photo);

        KMLScriptItem.Recovery search = new KMLScriptItem.Recovery();
        search.markTried(broken.folder, broken.filename);
        assertSame(adaptive, search.next(scripts, 'D'));
        assertEquals("assets/calculators/", adaptive.directory());
        assertSame(alternate, search.next(scripts, 'D'));
        assertSame(photo, search.next(scripts, 'D'));
        assertEquals("assets/photofaces/", photo.directory());
        assertNull(search.next(scripts, 'D'));
        assertSame(broken, new KMLScriptItem.Recovery().next(scripts, 'D'));
    }
}
