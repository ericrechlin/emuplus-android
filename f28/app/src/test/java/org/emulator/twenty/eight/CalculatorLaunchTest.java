package org.emulator.twenty.eight;

import java.io.File;
import java.nio.file.Files;
import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;
import static org.junit.Assert.*;
import static org.emulator.twenty.eight.CalculatorLaunch.*;

public class CalculatorLaunchTest {
    @Rule public TemporaryFolder temp = new TemporaryFolder();

    @Test public void aSecondLaunchCannotReplaceAnExistingStack() throws Exception {
        File dir = new File(temp.getRoot(), "states");
        File original = CalculatorLaunch.createPrivateState(dir);
        assertEquals("HP-28C.e28c", original.getName());
        byte[] saved = {1, 2, 3};
        Files.write(original.toPath(), saved);
        File second = CalculatorLaunch.createPrivateState(dir);
        Files.write(second.toPath(), new byte[] {0});
        assertArrayEquals(saved, Files.readAllBytes(original.toPath()));
    }

    @Test public void aShortcutReusesACompatibleCalculator() {
        assertEquals(FaceAction.KEEP, shortcut('P', "a.kml", null, "P", "a.kml", null));
        assertEquals(FaceAction.SWITCH, shortcut('P', "a.kml", null, "P", "b.kml", null));
        assertEquals(FaceAction.SWITCH, shortcut('C', "a.kml", null, "C", "a.kml", "custom"));
        assertEquals(FaceAction.NEW, shortcut('C', "a.kml", null, "P", "b.kml", null));
        assertEquals(FaceAction.NEW, shortcut((char)0, null, null, "P", "a.kml", null));
    }
}
