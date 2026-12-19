package org.emuplus.app;

import android.app.Activity;
import android.content.Intent;
import android.os.Bundle;

/** Opens the calculator that was open last; the first time, the list of models. */
public class LauncherActivity extends Activity {
    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        Models.Family last = Models.lastFamily(this);
        Intent intent = last != null ? Models.open(this, last) : new Intent(this, ModelListActivity.class).putExtra(Models.EXTRA_MAIN_ONLY, true);
        startActivity(intent);
        finish();
    }
}
