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

package org.emuplus.app;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertNotNull;
import static org.junit.Assert.assertNull;

import org.emulator.calculator.StateKind;
import org.junit.Test;

public class StateKindTest {
    @Test public void theFirstBytesNameTheFamily() {
        assertEquals("f28", StateKind.of("Emu28 Document\u00fe\0"));
        assertEquals("f42", StateKind.of("Emu42 Document\u00fe\0"));
        assertEquals("f48", StateKind.of("Emu48 Document\u00fe\0"));
        assertEquals("f48", StateKind.of("Emu38 Document\u00fe\0"));
        assertEquals("f71", StateKind.of("Emu71 Document\u00fe\0"));
        for (String id : new String[] {"f28", "f42", "f48", "f71"}) assertNotNull(Models.Family.of(id));
    }

    @Test public void otherFilesHaveNone() {
        assertNull(StateKind.of(""));
        assertNull(StateKind.of("Emu48"));
        assertNull(StateKind.of("HPHP48-R"));
        assertNull(StateKind.of("Emu99 Document\u00fe\0"));
    }
}
