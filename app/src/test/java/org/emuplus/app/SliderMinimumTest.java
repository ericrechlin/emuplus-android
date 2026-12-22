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
import static org.junit.Assert.assertTrue;

import org.junit.Test;
import org.w3c.dom.Element;
import org.w3c.dom.NodeList;

import java.io.File;

/** The sliders of the settings read their lowest value from app:min; android:min is ignored, and the slider goes down to 0. */
public class SliderMinimumTest {
    @Test public void everyLowestValueIsReadByTheSlider() throws Exception {
        int sliders = 0;
        for (String family : new String[] {"f28", "f42", "f48", "f71"}) {
            File file = new File("../" + family + "/app/src/main/res/xml/" + family + "_pref_general.xml");
            if (!file.isFile()) file = new File(family + "/app/src/main/res/xml/" + family + "_pref_general.xml");
            NodeList all = javax.xml.parsers.DocumentBuilderFactory.newInstance().newDocumentBuilder().parse(file)
                    .getElementsByTagName("SeekBarPreference");
            for (int i = 0; i < all.getLength(); i++, sliders++) {
                Element slider = (Element) all.item(i);
                String ignored = slider.getAttribute("android:min");
                assertTrue(family + " " + slider.getAttribute("android:key") + ": android:min=" + ignored,
                        ignored.isEmpty() || ignored.equals("0"));
                if (slider.getAttribute("android:key").equals("settings_hpil_loop_timeout"))
                    assertEquals("100", slider.getAttribute("app:min"));
                if (slider.getAttribute("android:key").equals("settings_hpil_connect_timeout"))
                    assertEquals("1000", slider.getAttribute("app:min"));
            }
        }
        assertTrue("sliders found: " + sliders, sliders >= 4);
    }
}
