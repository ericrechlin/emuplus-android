package org.emuplus.app;

import android.app.Activity;
import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.widget.Toast;

import java.io.InputStream;

/**
 * Sends a state file to the calculator it belongs to. The family is read from the first bytes
 * of the file ("Emu48 Document", ...), whatever the file is called.
 */
public class OpenFileActivity extends Activity {
    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        Intent in = getIntent();
        Uri uri = in.getData();
        if (uri == null) uri = in.getParcelableExtra(Intent.EXTRA_STREAM);
        Models.Family family = null;
        if (uri != null) {
            try (InputStream s = getContentResolver().openInputStream(uri)) {
                byte[] head = new byte[16];
                int n = 0;
                while (s != null && n < head.length) {
                    int r = s.read(head, n, head.length - n);
                    if (r < 0) break;
                    n += r;
                }
                family = familyOf(new String(head, 0, n, java.nio.charset.StandardCharsets.ISO_8859_1));
            } catch (Exception e) {
                family = null;
            }
        }
        if (family == null) {
            Toast.makeText(this, R.string.not_a_calculator_file, Toast.LENGTH_LONG).show();
        } else {
            Intent out = new Intent(in);
            out.setComponent(new android.content.ComponentName(getPackageName(), family.activityPackage + ".MainActivity"));
            out.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
            startActivity(out);
        }
        finish();
    }

    /** The family named by the signature at the start of a state file, or null. */
    static Models.Family familyOf(String head) {
        if (head.startsWith("Emu28 Document")) return Models.Family.F28;
        if (head.startsWith("Emu42 Document")) return Models.Family.F42;
        if (head.startsWith("Emu48 Document") || head.startsWith("Emu38 Document")) return Models.Family.F48;
        if (head.startsWith("Emu71 Document")) return Models.Family.F71;
        return null;
    }
}
