package org.emuplus.app;

import android.app.Activity;
import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.widget.Toast;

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
        if (uri != null && "content".equals(uri.getScheme())) {    // other apps come here: never a path of this app
            try {
                family = Models.Family.of(org.emulator.calculator.StateKind.of(this, uri.toString()));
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
}
