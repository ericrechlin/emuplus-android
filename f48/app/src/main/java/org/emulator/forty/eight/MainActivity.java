// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License along
// with this program; if not, write to the Free Software Foundation, Inc.,
// 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.

package org.emulator.forty.eight;

import android.app.Activity;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Context;
import android.content.DialogInterface;
import android.content.Intent;
import android.content.res.AssetManager;
import android.content.res.Configuration;
import android.graphics.Bitmap;
import android.graphics.Color;
import android.graphics.drawable.BitmapDrawable;
import android.graphics.drawable.Drawable;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.ParcelFileDescriptor;
import android.os.Vibrator;
import android.os.VibratorManager;
import android.util.Log;
import android.view.LayoutInflater;
import android.view.Menu;
import android.view.MenuItem;
import android.view.SubMenu;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.ImageButton;
import android.widget.ImageView;
import android.widget.TextView;
import android.widget.Toast;

import androidx.annotation.NonNull;
import androidx.annotation.Nullable;
import androidx.appcompat.app.AlertDialog;
import androidx.appcompat.app.AppCompatActivity;
import androidx.core.content.FileProvider;
import androidx.core.graphics.Insets;
import androidx.core.view.GravityCompat;
import androidx.core.view.ViewCompat;
import androidx.core.view.WindowCompat;
import androidx.core.view.WindowInsetsCompat;
import androidx.core.view.WindowInsetsControllerCompat;
import androidx.documentfile.provider.DocumentFile;
import androidx.drawerlayout.widget.DrawerLayout;

import com.google.android.material.navigation.NavigationView;

import org.emulator.calculator.CalculatorOrientation;
import org.emulator.calculator.FaceShortcuts;
import org.emulator.calculator.EmuApplication;
import org.emulator.calculator.InfoFragment;
import org.emulator.calculator.KmlChoice;
import org.emulator.calculator.InfoWebFragment;
import org.emulator.calculator.LCDOverlappingView;
import org.emulator.calculator.MainScreenView;
import org.emulator.calculator.NativeLib;
import org.emulator.calculator.PrinterSimulator;
import org.emulator.calculator.PrinterSimulatorFragment;
import org.emulator.calculator.Serial;
import org.emulator.calculator.Settings;
import org.emulator.calculator.Utils;
import org.emulator.calculator.FailedSave;
import org.emulator.calculator.UnsavedState;
import org.emulator.calculator.usbserial.DevicesFragment;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.ByteBuffer;
import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.Collections;
import java.util.Date;
import java.util.HashMap;
import java.util.HashSet;
import java.util.LinkedHashMap;
import java.util.Map;
import java.util.Locale;
import java.util.Set;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

public class MainActivity extends AppCompatActivity implements NavigationView.OnNavigationItemSelectedListener, org.emulator.calculator.KeptCalculator.Screen {

    private static final String TAG = "MainActivity";
	private final boolean debug = false;
	private Settings settings;
    private CalculatorOrientation calculatorOrientation;
    private NavigationView navigationView;
    private DrawerLayout drawer;
    private org.emulator.calculator.MenuSwipe menuSwipe;
    private MainScreenView mainScreenView;
    private LCDOverlappingView lcdOverlappingView;
    private ImageButton imageButtonMenu;
	private Vibrator vibrator;

    public static final int INTENT_GETOPENFILENAME = 1;
    public static final int INTENT_GETSAVEFILENAME = 2;
    public static final int INTENT_OBJECT_LOAD = 3;
    public static final int INTENT_OBJECT_SAVE = 4;
    public static final int INTENT_PORT2LOAD = 6;
    public static final int INTENT_PICK_KML_FOLDER_FOR_NEW_FILE = 7;
    public static final int INTENT_PICK_KML_FOLDER_FOR_CHANGING = 8;
	public static final int INTENT_PICK_KML_FOLDER_FOR_SECURITY = 10;
	public static final int INTENT_PICK_KML_FOLDER_FOR_KML_NOT_FOUND = 11;
    public static final int INTENT_MACRO_LOAD = 13;
    public static final int INTENT_MACRO_SAVE = 14;
	public static final int INTENT_CREATE_FLASH_ROM = 15;
	public static final int INTENT_LOAD_FLASH_ROM = 16;
	public static final int INTENT_SAVE_FLASH_ROM = 17;
	public static final int INTENT_SAVE_CARD = 18;

	public static String intentPickKmlFolderForUrlToOpen;
	public String urlToOpenInIntentPort2Load;
	public String kmlScriptFolderInIntentPort2Load;

	private final String kmlMimeType = "application/vnd.google-earth.kml+xml";
    private boolean kmlFolderUseDefault = true;
    private String kmlFolderURL = "";
	private boolean kmlFolderChange = true;

	private boolean saveWhenLaunchingActivity = true;
    private final org.emulator.calculator.PendingSaveAs pendingSaveAs = new org.emulator.calculator.PendingSaveAs();
    private final org.emulator.calculator.OpenCalculator.Requests requests = new org.emulator.calculator.OpenCalculator.Requests();

    @Override protected void onSaveInstanceState(Bundle state) {
        super.onSaveInstanceState(state);
        pendingSaveAs.save(state);
        requests.save(state);
    }

    private boolean[] objectsToSaveItemChecked = null;

    // Most Recently Used state files
    private final int MRU_ID_START = 10000;
    private final int MAX_MRU = 5;
    private final LinkedHashMap<String, String> mruLinkedHashMap = new LinkedHashMap<String, String>(5, 1.0f, true) {
        @Override
        protected boolean removeEldestEntry(Entry eldest) {
            return size() > MAX_MRU;
        }
    };
	private final HashMap<Integer, String> mruByMenuId = new HashMap<>();

    private final PrinterSimulator printerSimulator = new PrinterSimulator();
    private final PrinterSimulatorFragment fragmentPrinterSimulator = new PrinterSimulatorFragment();
    private org.emulator.calculator.SidePanel sidePanel;
    private Bitmap bitmapIcon;


    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        if (pendingSaveAs.restore(savedInstanceState)) saveWhenLaunchingActivity = false;
        requests.restore(savedInstanceState);

        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
            WindowCompat.setDecorFitsSystemWindows(getWindow(), false);
            getWindow().setStatusBarColor(android.graphics.Color.TRANSPARENT);
            getWindow().setNavigationBarColor(android.graphics.Color.TRANSPARENT);
            getWindow().setStatusBarContrastEnforced(false);
            getWindow().setNavigationBarContrastEnforced(false);
        }
        setContentView(R.layout.f48_activity_main);
        drawer = findViewById(R.id.drawer_layout);
        org.emulator.calculator.EdgeGesture.keepLeftEdgeForTheSideMenu(drawer);
        menuSwipe = new org.emulator.calculator.MenuSwipe(this, drawer);
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
            ViewCompat.setOnApplyWindowInsetsListener(drawer, (view, windowInsets) -> {
                Insets insets = windowInsets.getInsets(WindowInsetsCompat.Type.systemBars()
                        | WindowInsetsCompat.Type.displayCutout());
                ViewGroup.MarginLayoutParams margins = (ViewGroup.MarginLayoutParams) view.getLayoutParams();
                if (margins.leftMargin != insets.left || margins.topMargin != insets.top
                        || margins.rightMargin != insets.right || margins.bottomMargin != insets.bottom) {
                    margins.setMargins(insets.left, insets.top, insets.right, insets.bottom);
                    view.setLayoutParams(margins);
                }
                if (mainScreenView != null)
                    mainScreenView.setKeyboardHeight(windowInsets.getInsets(WindowInsetsCompat.Type.ime()).bottom);
                return WindowInsetsCompat.CONSUMED;
            });
        }

        navigationView = findViewById(R.id.nav_view);
		navigationView.setNavigationItemSelectedListener(this);

		settings = EmuApplication.getSettings();
        // View > Rotate Calculator, and the layout a faceplate with both orientations shows
        calculatorOrientation = new CalculatorOrientation(settings, new CalculatorOrientation.Face() {
            @Override public int shown() { return NativeLib.getFaceOrientation(); }
            @Override public void orient(boolean landscape) { NativeLib.orientFace(landscape); }
        }, false);
	    settings.setIsDefaultSettings(true);

	    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
		    vibrator = ((VibratorManager)getSystemService(Context.VIBRATOR_MANAGER_SERVICE)).getDefaultVibrator();
	    } else {
		    // Deprecated in API 31
		    vibrator = (Vibrator) getSystemService(Context.VIBRATOR_SERVICE);
	    }

        ViewGroup mainScreenContainer = findViewById(R.id.main_screen_container);
        mainScreenView = new MainScreenView(this);
	    mainScreenView.setId(R.id.main_screen_view);
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.LOLLIPOP)
            mainScreenView.setStatusBarColor(androidx.core.content.ContextCompat.getColor(this,
                    (getResources().getConfiguration().uiMode & Configuration.UI_MODE_NIGHT_MASK)
                            == Configuration.UI_MODE_NIGHT_YES ? android.R.color.black : android.R.color.white));
        mainScreenContainer.addView(mainScreenView, 0, new ViewGroup.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.MATCH_PARENT));

        lcdOverlappingView = new LCDOverlappingView(this, mainScreenView);
        lcdOverlappingView.setVisibility(View.GONE);
        mainScreenContainer.addView(lcdOverlappingView, 1, new FrameLayout.LayoutParams(0, 0));
        sidePanel = org.emulator.calculator.SidePanel.install(this, mainScreenContainer, printerSimulator);
        mainScreenView.setOnBackgroundChanged(() -> { if (mainScreenView.getVisibility() == View.VISIBLE) colorMenuButton(); });

        imageButtonMenu = findViewById(R.id.button_menu);
        imageButtonMenu.setOnClickListener(v -> {
            if(drawer != null)
                drawer.openDrawer(GravityCompat.START);
        });
        showCalculatorView(false);
        drawer.addDrawerListener(new DrawerLayout.SimpleDrawerListener() {
            @Override
            public void onDrawerStateChanged(int newState) {
                if (newState != DrawerLayout.STATE_IDLE) updateNavigationDrawerItems();
            }
        });

        AssetManager assetManager = getResources().getAssets();
        org.emulator.calculator.EngineOwner.claim(this, previous);
        NativeLib.start(assetManager, this);
        flashKeptHere = false;      // the engine that had it has stopped, also when only the window is made anew: now it is in the copy alone

        // By default Port1 is set; that of a calculator that is still open stays as it is
        boolean open = NativeLib.isDocumentAvailable();
        setPort1Settings(!open || NativeLib.getPort1Plugged(), !open || NativeLib.getPort1Writable());

        Set<String> savedMRU = settings.getStringSet("MRU", null);
        if(savedMRU != null) {
            for (String url : savedMRU) {
                if(url != null && !url.isEmpty())
                    mruLinkedHashMap.put(url, null);
            }
        }
        updateMRU();
        updateFromPreferences(null, false);

        updateNavigationDrawerItems();


        fragmentPrinterSimulator.setPrinterSimulator(printerSimulator);
        printerSimulator.setOnPrinterOutOfPaperListener((currentLine, maxLine, currentPixelRow, maxPixelRow) -> runOnUiThread(
                () -> Toast.makeText(MainActivity.this, String.format(Locale.US, getString(R.string.f48_message_printer_out_of_paper), maxLine, maxPixelRow), Toast.LENGTH_LONG).show()
                )
        );


        //android.os.Debug.waitForDebugger();


        FailedSave.beforeOpening(this);
        NativeLib.setFlashCopy(keptFlash().getPath());
        String documentToOpenUrl = settings.getString("lastDocument", "");
        Uri documentToOpenUri;
        // Not again when Android creates the activity anew: then the calculator that was open last comes back.
        Intent intent = org.emulator.calculator.LaunchIntent.toCarryOut(getIntent(), savedInstanceState != null);
        if(intent != null) {
            String action = intent.getAction();
            if(action != null) {
                if (action.equals(Intent.ACTION_VIEW)) {
                    documentToOpenUri = intent.getData();
                    if (documentToOpenUri != null) {
                        String scheme = documentToOpenUri.getScheme();
                        if(scheme != null && scheme.compareTo("file") == 0)
                            documentToOpenUrl = null;
                        else
                            documentToOpenUrl = documentToOpenUri.toString();
                    }
                } else if (action.equals(Intent.ACTION_SEND)) {
                    documentToOpenUri = intent.getParcelableExtra(Intent.EXTRA_STREAM);
                    if (documentToOpenUri != null) {
                        documentToOpenUrl = documentToOpenUri.toString();
                    }
                }
            }
        }

        // A home-screen shortcut goes on with the calculator that was open last when that shows the
        // shortcut's faceplate; only another faceplate makes a new calculator.
        boolean unsaved = UnsavedState.file(this).isFile(), lastShown = false;
        if (!unsaved && intent != null && FaceShortcuts.OPEN_FACE.equals(intent.getAction())
                && documentToOpenUrl != null && !documentToOpenUrl.isEmpty()) {
            try {
                onFileOpen(documentToOpenUrl, null, null);
            } catch (Exception e) {
                if(debug && e.getMessage() != null) Log.e(TAG, e.getMessage());
            }
            lastShown = NativeLib.isDocumentAvailable();
        }
        if (unsaved) {
            // The calculator that was never saved comes back first. What this start asks for is
            // then handled as in the running app, which offers to save it.
            try {
                onFileOpen(UnsavedState.file(this).getAbsolutePath(), null, null);
            } catch (Exception e) {
                if(debug && e.getMessage() != null) Log.e(TAG, e.getMessage());
            }
            if (intent != null) onNewIntent(intent);
        } else if (openFaceShortcut(intent, lastShown)) {
            documentToOpenUrl = null;
        } else if (lastShown) {
            // not a shortcut this app pinned: the last calculator stays
        } else if(documentToOpenUrl != null && !documentToOpenUrl.isEmpty())
            try {
            	// FileOpen auto-open.
                onFileOpen(documentToOpenUrl, intent, null);
            } catch (SecurityException e) {
	            showAlert(getString(R.string.message_open_security_open_last_document), true);
	            if(debug && e.getMessage() != null) Log.e(TAG, e.getMessage());
            } catch (Exception e) {
                if(debug && e.getMessage() != null) Log.e(TAG, e.getMessage());
            }
        else {
            changeKMLFolder(null);
            extractKMLScripts();
            for (KMLScriptItem item : kmlScripts) {
                if (item.filename.equals("real48gx-adaptive.kml") && prepareSkin(item)) {
                    newFileFromKML(item.filename, item.folder, false);
                    break;
                }
            }
        }
        FailedSave.afterOpening(this);
        android.content.IntentFilter packages = new android.content.IntentFilter();
        packages.addAction(Intent.ACTION_PACKAGE_ADDED);
        packages.addAction(Intent.ACTION_PACKAGE_REMOVED);
        packages.addDataScheme("package");
        androidx.core.content.ContextCompat.registerReceiver(this, packageChanges, packages,
                androidx.core.content.ContextCompat.RECEIVER_EXPORTED);
    }

    @Override
    protected void onNewIntent(Intent intent) {
        previous.cancelOpen();
        dismissCardWarning();
        super.onNewIntent(intent);
        if (openFaceShortcut(intent, true)) return;
        // launchMode="singleTop": a second "Open with" (or a file sent here by the file router)
        // while the activity is running must open the new document instead of being ignored.
        Uri sent = null;
        if (intent != null && Intent.ACTION_VIEW.equals(intent.getAction())) sent = intent.getData();
        else if (intent != null && Intent.ACTION_SEND.equals(intent.getAction())) sent = intent.getParcelableExtra(Intent.EXTRA_STREAM);
        final Uri documentToOpenUri = sent;
        if (documentToOpenUri != null && documentToOpenUri.getScheme() != null && !"file".equals(documentToOpenUri.getScheme())
                && org.emulator.calculator.StateKind.isForThisFamily(this, documentToOpenUri.toString(), intent)) {
            ensureDocumentSaved(() -> {
                setIntent(intent);
                try {
                    onFileOpen(documentToOpenUri.toString(), intent, null);
                } catch (SecurityException e) {
                    showAlert(getString(R.string.message_open_security_open_last_document), true);
                } catch (Exception e) {
                    if (debug && e.getMessage() != null) Log.e(TAG, e.getMessage());
                }
            });
        }
    }

    @Override
    public boolean dispatchTouchEvent(android.view.MotionEvent event) {
        // a swipe from the left edge opens the side menu, also where the drawer's own edge cannot be reached
        if (menuSwipe != null && menuSwipe.onTouch(event, super::dispatchTouchEvent)) return true;
        return super.dispatchTouchEvent(event);
    }

    @Override public void saveCalculatorAs() { OnFileSaveAs(); }
    @Override public void openCalculator(String url) { ensureDocumentSaved(() -> onFileOpen(url, null, null)); }
    @Override public void calculatorHasNoFile() { displayFilename(""); }

    @Override
    protected void onResume() {
        super.onResume();
        getWindow().getDecorView().post(() -> org.emulator.calculator.KeptCalculator.tell(this));
        FailedSave.onReturn(this);
        leaving = false;
        flashOnReturn();
        getWindow().getDecorView().post(this::cardOnReturn);
        FaceShortcuts.refreshLabels(this);
        updateFromPreferences("settings_hide_button_menu", true);    // another calculator may have changed it
        sidePanel.refresh(EmuApplication.getSettings().getBoolean("settings_side_panel", false),
                EmuApplication.getSettings().getBoolean("settings_side_panel_left", false));
    }

    private void pinFaceShortcut() {
        if (!NativeLib.isDocumentAvailable()) return;
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.O) {
            showAlert(getString(R.string.shortcut_unavailable), false);
            return;
        }
        android.content.pm.ShortcutManager manager = getSystemService(android.content.pm.ShortcutManager.class);
        if (manager == null || !manager.isRequestPinShortcutSupported()) {
            showAlert(getString(R.string.shortcut_unavailable), false);
            return;
        }
        String script = NativeLib.getCurrentKml();
        if (script == null || script.isEmpty()) return;
        String folder = kmlFolderUseDefault ? "" : kmlFolderURL;
        Intent intent = new Intent(FaceShortcuts.OPEN_FACE).setClass(this, MainActivity.class)
                .addFlags(Intent.FLAG_ACTIVITY_CLEAR_TOP | Intent.FLAG_ACTIVITY_SINGLE_TOP)
                .putExtra(FaceShortcuts.EXTRA_KML, script).putExtra(FaceShortcuts.EXTRA_FOLDER, folder);
        extractKMLScripts();
        String title = script;
        for (KMLScriptItem item : kmlScripts) {
            if (script.equals(item.filename) && item.title != null && !item.title.isEmpty()) {
                title = item.title;
                break;
            }
        }
        Bitmap face = mainScreenView.getBitmap();
        android.graphics.drawable.Icon icon = android.graphics.drawable.Icon.createWithResource(this, R.mipmap.f48_ic_launcher);
        if (face != null && face.getWidth() > 0 && face.getHeight() > 0) {
            icon = FaceShortcuts.icon(this, face);
        }
        String id = java.util.UUID.nameUUIDFromBytes((folder + "\n" + script)
                .getBytes(java.nio.charset.StandardCharsets.UTF_8)).toString();
        try {
            if (FaceShortcuts.pin(this, manager, id, script, title, icon, intent)) return;
        } catch (RuntimeException ex) {
            Log.w(TAG, "Could not pin face shortcut", ex);
        }
        showAlert(getString(R.string.shortcut_failed), false);
    }

    // New calculator: one list of all models, owned by the app's first screen.
    private void openModelList() {
        startActivity(new Intent().setClassName(getPackageName(), "org.emuplus.app.ModelListActivity"));
    }

    private boolean openFaceShortcut(Intent intent, boolean running) {
        // org.emuplus.action.NEW_FACE: the model list asks for a new calculator with a bundled face.
        boolean fresh = intent != null && "org.emuplus.action.NEW_FACE".equals(intent.getAction());
        if (intent == null || !(fresh || FaceShortcuts.OPEN_FACE.equals(intent.getAction()))) return false;
        String script = fresh ? intent.getStringExtra("script") : intent.getStringExtra(FaceShortcuts.EXTRA_KML);
        String folder = fresh ? "" : intent.getStringExtra(FaceShortcuts.EXTRA_FOLDER);
        if (script == null || script.isEmpty() || folder == null) return false;
        // MainActivity is exported: open only faces this app pinned itself.
        if (!fresh && (Build.VERSION.SDK_INT < Build.VERSION_CODES.O || !FaceShortcuts.isPinned(this, script, folder))) {
            Log.w(TAG, "Ignoring a face shortcut that is not pinned by this app");
            return false;
        }
        // A shortcut to the faceplate that is shown has nothing to do. New always makes a new calculator.
        if (!fresh && running && NativeLib.isDocumentAvailable() && script.equals(NativeLib.getCurrentKml())
                && (kmlFolderUseDefault ? folder.isEmpty() : folder.equals(kmlFolderURL))) return true;
        Runnable open = () -> {
            if (!folder.isEmpty() && !canReadFaceFolder(folder)) {
                showAlert(getString(R.string.shortcut_skin_missing), false);
                return;
            }
            String oldFolder = kmlFolderUseDefault ? null : kmlFolderURL;
            changeKMLFolder(folder.isEmpty() ? null : folder);
            extractKMLScripts();
            for (KMLScriptItem item : kmlScripts) {
                if (script.equals(item.filename) && prepareSkin(item)) {
                    newFileFromKML(item.filename, item.folder, false);
                    return;
                }
            }
            changeKMLFolder(oldFolder);
            showAlert(getString(R.string.shortcut_skin_missing), false);
        };
        if (running) ensureDocumentSaved(open);
        else open.run();
        return true;
    }

    private boolean canReadFaceFolder(String folder) {
        for (android.content.UriPermission permission : getContentResolver().getPersistedUriPermissions()) {
            if (permission.isReadPermission() && folder.equals(permission.getUri().toString())) return true;
        }
        return false;
    }

    private androidx.preference.Preference sdCardPreference;
    private boolean importingSdCard;
    private long documentId;
    private SdCardImport pendingImport;

    // The same script and even the same state file can be reopened while an import is running.
    static final class SdCardImport {
        private final long documentId;
        private final String script;

        SdCardImport(long documentId, String script) {
            this.documentId = documentId;
            this.script = script;
        }

        boolean matches(long currentId, String currentScript) {
            return documentId == currentId && java.util.Objects.equals(script, currentScript);
        }
    }

    private final androidx.activity.result.ActivityResultLauncher<String[]> sdCardPicker =
            registerForActivityResult(new androidx.activity.result.contract.ActivityResultContracts.OpenDocument(),
                    this::importSdCard);

    private String sdCardSummary() {
        String image = NativeLib.getSdCard();
        return image.isEmpty() ? getString(NativeLib.supportsSdCard()
                ? R.string.sd_card_none : R.string.sd_card_only_49) : new java.io.File(image).getName();
    }

    void updateSdCardSummary(androidx.preference.Preference preference) {
        preference.setSummary(sdCardSummary());
    }

    void showSdCardSettings(androidx.preference.Preference preference) {
        sdCardPreference = preference;
        showSdCardManager();
    }

    private void showSdCardManager() {
        if (!NativeLib.supportsSdCard()) {
            showAlert(getString(R.string.sd_card_only_49), false);
            return;
        }
        if (importingSdCard) return;

        View actions = getLayoutInflater().inflate(R.layout.alert_manage_sd_card, null);
        TextView summary = actions.findViewById(R.id.sd_card_summary);
        summary.setText(sdCardSummary());
        AlertDialog dialog = new AlertDialog.Builder(this).setTitle(R.string.sd_card_title)
                .setView(actions)
                .setNegativeButton(android.R.string.cancel, null)
                .show();
        actions.findViewById(R.id.sd_card_create).setOnClickListener(view -> {
            dialog.dismiss();
            createSdCard();
        });
        actions.findViewById(R.id.sd_card_select).setOnClickListener(view -> {
            dialog.dismiss();
            selectSdCard();
        });
        actions.findViewById(R.id.sd_card_import).setOnClickListener(view -> {
            dialog.dismiss();
            pendingImport = new SdCardImport(documentId, NativeLib.getCurrentKml());
            sdCardPicker.launch(new String[]{"*/*"});
        });
        View eject = actions.findViewById(R.id.sd_card_eject);
        eject.setEnabled(!NativeLib.getSdCard().isEmpty());
        eject.setOnClickListener(view -> {
            dialog.dismiss();
            mountSdCard("", 0);
        });
    }

    private java.io.File sdCardDirectory() {
        return new java.io.File(getFilesDir(), "sd-cards");
    }

    private void createSdCard() {
        String[] choices = new String[8];
        for (int i = 0; i < choices.length; i++) choices[i] = getString(R.string.sd_card_size, 16 << i);
        new AlertDialog.Builder(this).setTitle(R.string.sd_card_create).setItems(choices, (dialog, which) -> {
            int size = 16 << which;
            java.io.File directory = sdCardDirectory();
            directory.mkdirs();
            int sequence = 1;
            java.io.File image;
            do {
                image = new java.io.File(directory, "SD-" + size + "MB-" + sequence++ + ".img");
            } while (image.exists());
            mountSdCard(image.getAbsolutePath(), size);
        }).show();
    }

    private void selectSdCard() {
        java.io.File[] images = sdCardDirectory().listFiles(file -> file.isFile() && file.getName().endsWith(".img"));
        if (images == null) images = new java.io.File[0];
        java.util.Arrays.sort(images);
        final java.io.File[] choices = images;
        AlertDialog.Builder dialog = new AlertDialog.Builder(this).setTitle(R.string.sd_card_select)
                .setNegativeButton(android.R.string.cancel, null);
        if (choices.length == 0) {
            dialog.setMessage(R.string.sd_card_no_images);
        } else {
            String[] names = new String[choices.length];
            for (int i = 0; i < choices.length; i++) names[i] = choices[i].getName();
            dialog.setItems(names, (selection, which) -> mountSdCard(choices[which].getAbsolutePath(), 0));
        }
        dialog.show();
    }

    private boolean mountSdCard(String path, int size) {
        boolean mounted = NativeLib.changeSdCard(path, size);
        if (!mounted) showAlert(getString(size == 0 ? R.string.sd_card_bad_image : R.string.sd_card_create_failed), true);
        if (sdCardPreference != null) updateSdCardSummary(sdCardPreference);
        return mounted;
    }

    private void importSdCard(Uri uri) {
        SdCardImport request = pendingImport;
        pendingImport = null;
        if (uri == null || importingSdCard) return;
        importingSdCard = true;
        new Thread(() -> {
            java.io.File directory = sdCardDirectory();
            directory.mkdirs();
            java.io.File image = null;
            try (java.io.InputStream input = getContentResolver().openInputStream(uri)) {
                if (input == null) throw new java.io.IOException("Image is unavailable");
                image = java.io.File.createTempFile("SD-import-", ".tmp", directory);
                long bytes = 0;
                try (java.io.FileOutputStream output = new java.io.FileOutputStream(image)) {
                    byte[] buffer = new byte[65536];
                    int read;
                    while ((read = input.read(buffer)) != -1) {
                        bytes += read;
                        if (bytes > (2048L << 20)) throw new java.io.IOException("Image is too large");
                        output.write(buffer, 0, read);
                    }
                }
                if (bytes < (16L << 20) || (bytes & ((1 << 20) - 1)) != 0)
                    throw new java.io.IOException("Invalid image size");
                java.io.File finished = new java.io.File(directory, image.getName().replace(".tmp", ".img"));
                if (!image.renameTo(finished)) throw new java.io.IOException("Could not save image");
                image = finished;
            } catch (java.io.IOException | SecurityException ex) {
                if (image != null) image.delete();
                image = null;
                Log.w(TAG, "SD image import failed", ex);
            }
            final java.io.File copy = image;
            runOnUiThread(() -> {
                importingSdCard = false;
                if (isFinishing() || isDestroyed()) return;
                if (copy == null) {
                    showAlert(getString(R.string.sd_card_import_failed), true);
                // Keep the finished image for manual selection if the calculator has changed.
                } else if (request != null && NativeLib.supportsSdCard()
                        && request.matches(documentId, NativeLib.getCurrentKml())
                        && !mountSdCard(copy.getAbsolutePath(), 0)) {
                    copy.delete();
                }
            });
        }, "import-sd-card").start();
    }

    private void updateMRU() {
        Menu menu = navigationView.getMenu();
        MenuItem recentsMenuItem = menu.findItem(R.id.nav_item_recents);
        SubMenu recentsSubMenu = null;
        if(recentsMenuItem != null) {
            recentsSubMenu = recentsMenuItem.getSubMenu();
            if (recentsSubMenu != null)
                recentsSubMenu.clear();
        }
	    mruByMenuId.clear();
        if (recentsSubMenu != null) {
            Set<String> mruLinkedHashMapKeySet = mruLinkedHashMap.keySet();
            String[] mrus = mruLinkedHashMapKeySet.toArray(new String[0]);
            for (int i = mrus.length - 1; i >= 0; i--) {
            	String mostRecentlyUsedFile = mrus[i];
                String displayName = getFilenameFromURL(mostRecentlyUsedFile);
                if(displayName == null || displayName.isEmpty() || displayName.equals(mostRecentlyUsedFile)) {
                	// We should remove this file because it seems impossible to get the display name of this Most Recently Used state file.
	                // It might be deleted or the permissions does not allow to reach it anymore.
	                mruLinkedHashMap.remove(mostRecentlyUsedFile);
                } else {
                	int menuId = MRU_ID_START + i;
	                mruByMenuId.put(menuId, mostRecentlyUsedFile);
	                recentsSubMenu.add(Menu.NONE, menuId, Menu.NONE, displayName);
                }
            }
        }
    }

    @Override
    protected void onPause() {
        org.emulator.calculator.StackPaste.cancel();
        leaving = true;
        if (!pendingSaveAs.pending()) FailedSave.keepUnsaved(this);
        org.emulator.calculator.DebuggerFragment.dismissIfShowing(getSupportFragmentManager());
    	// Following the Activity lifecycle (https://developer.android.com/reference/android/app/Activity),
	    // the data must be saved in the onPause() event instead of onStop() simply because the onStop
	    // method is killable and may lead to the data half saved!
	    if(saveWhenLaunchingActivity) {
		    settings.putStringSet("MRU", mruLinkedHashMap.keySet());
		    if (lcdOverlappingView != null)
			    lcdOverlappingView.saveViewLayout();

		    if (NativeLib.isDocumentAvailable() && settings.getBoolean("settings_autosave", true)) {
			    String currentFilename = NativeLib.getCurrentFilename();
			    if (currentFilename == null || currentFilename.isEmpty())
				    port2CardFailed();
			    else {
				    int result = NativeLib.onFileSave();
				    if (result == NativeLib.FILE_CHANGED) FailedSave.saved(this);
				    else if (!finishSave(result, () -> documentSaved(currentFilename, null, null), null)) FailedSave.whileLeaving(this);
			    }
		    }

		    settings.saveApplicationSettings();

		    documents.clearFolder();
	    }
        keepFlash();

        super.onPause();
    }

    @Override
    protected void onDestroy() {
        dismissCardWarning();
        //onDestroy is never called!
        unregisterReceiver(packageChanges);
        org.emulator.calculator.EngineOwner.release(this);
        super.onDestroy();
    }

    @Override
    public void onBackPressed() {
        if (drawer.isDrawerOpen(GravityCompat.START)) {
            drawer.closeDrawer(GravityCompat.START);
        } else {
            super.onBackPressed();
        }
    }

    @Override
    public boolean onCreateOptionsMenu(Menu menu) {
        // Inflate the menu; this adds items to the action bar if it is present.
        getMenuInflater().inflate(R.menu.menu_main, menu);
        return true;
    }

    @Override
    public boolean onOptionsItemSelected(MenuItem item) {
        // Handle action bar item clicks here. The action bar will
        // automatically handle clicks on the Home/Up button, so long
        // as you specify a parent activity in AndroidManifest.xml.
        int id = item.getItemId();

        //noinspection SimplifiableIfStatement
        if (id == R.id.action_settings) {
            OnSettings();
            return true;
        }

        return super.onOptionsItemSelected(item);
    }

    @Override
    public boolean onNavigationItemSelected(@NonNull MenuItem item) {
        // Handle navigation view item clicks here.
        int id = item.getItemId();
        if (id == R.id.nav_new) {
            openModelList();
        } else if (id == R.id.nav_open) {
            OnFileOpen();
        } else if (id == R.id.nav_save) {
            OnFileSave();
        } else if (id == R.id.nav_save_as) {
            OnFileSaveAs();
        } else if (id == R.id.nav_close) {
            OnFileClose();
        } else if (id == R.id.nav_settings) {
            OnSettings();
        } else if (id == R.id.nav_load_object) {
            OnObjectLoad();
        } else if (id == R.id.nav_save_object) {
            OnObjectSave();
        } else if (id == R.id.nav_copy_fullscreen) {
            OnViewCopyFullscreen();
        } else if (id == R.id.nav_copy_screen) {
            OnViewCopy();
//        } else if (id == R.id.nav_copy_stack_visible) {
//	        OnStackCopyVisible();
        } else if (id == R.id.nav_copy_stack) {
            OnStackCopy();
        } else if (id == R.id.nav_paste_stack) {
            OnStackPaste();
        } else if (id == R.id.nav_reset_calculator) {
            OnViewReset();
        } else if (id == R.id.nav_backup_save) {
            OnBackupSave();
        } else if (id == R.id.nav_backup_restore) {
            OnBackupRestore();
        } else if (id == R.id.nav_backup_delete) {
            OnBackupDelete();
        } else if (id == R.id.nav_add_home_shortcut) {
            pinFaceShortcut();
        } else if (id == R.id.nav_rotate_calculator) {
            calculatorOrientation.rotate(getResources().getConfiguration());
        } else if (id == R.id.nav_change_kml_script) {
            OnViewScript();
        } else if (id == R.id.nav_show_kml_script_compilation_result) {
            showKMLLogForce();
        } else if (id == R.id.nav_show_printer) {
            OnViewPrinter();
        } else if (id == R.id.nav_virtual_keyboard) {
            OnToggleVirtualKeyboard();
        } else if (id == R.id.nav_manage_flash_rom) {
	        OnManageFlashROM();
        } else if (id == R.id.nav_manage_sd_card) {
            showSdCardManager();
        } else if (id == R.id.nav_macro_record) {
            OnMacroRecord();
        } else if (id == R.id.nav_macro_play) {
            OnMacroPlay();
        } else if (id == R.id.nav_macro_stop) {
            OnMacroStop();
        } else if (id == R.id.nav_debugger) {
            OnToolDebug();
        } else if (id == R.id.nav_help) {
            OnTopics();
        } else if (id == R.id.nav_about) {
            OnAbout();
        } else if(id >= MRU_ID_START && id < MRU_ID_START + MAX_MRU) {
	        String url = mruByMenuId.get(id);
			if(url != null && !org.emulator.calculator.StateKind.isForThisFamily(this, url, null)) {
				removeMRU(url);
			} else if(url != null) {
				// Increase the file usage count
				mruLinkedHashMap.get(url);

				ensureDocumentSaved(() -> {
					// FileOpen from MRU.
					onFileOpen(url, null, null);
				});
			}
        }

        drawer.closeDrawer(GravityCompat.START);
        return true;
    }

    private void removeMRU(String url) {
        // We should remove this file from the MRU list because it might be deleted or the permissions does not allow to reach it anymore.
	    if(mruLinkedHashMap.containsKey(url)) {
		    mruLinkedHashMap.remove(url);
		    navigationView.post(this::updateMRU);
	    }
    }

    private void updateNavigationDrawerItems() {
        Menu menu = navigationView.getMenu();
        boolean isBackup = NativeLib.isBackup();
        int cCurrentRomType = NativeLib.getCurrentModel();
        int nMacroState = NativeLib.getMacroState();

        boolean uRun = NativeLib.isDocumentAvailable();
        boolean bObjectEnable = cCurrentRomType!='6' && cCurrentRomType!='A' && cCurrentRomType!='E' && cCurrentRomType!='P';  // CdB for HP: add apples
        boolean bStackCEnable = bObjectEnable;
        boolean bStackPEnable = bObjectEnable;

	    menu.findItem(R.id.nav_manage_flash_rom).setEnabled(uRun && (cCurrentRomType == 'X' || cCurrentRomType == 'Q'));
        menu.findItem(R.id.nav_manage_sd_card).setEnabled(NativeLib.supportsSdCard());

        menu.findItem(R.id.nav_save).setEnabled(uRun);
        menu.findItem(R.id.nav_save_as).setEnabled(uRun);
        menu.findItem(R.id.nav_close).setEnabled(uRun);
        menu.findItem(R.id.nav_load_object).setEnabled(uRun && bObjectEnable);
        menu.findItem(R.id.nav_save_object).setEnabled(uRun && bObjectEnable);
        menu.findItem(R.id.nav_copy_screen).setEnabled(uRun);
//	    menu.findItem(R.id.nav_copy_stack_visible).setEnabled(uRun && bBertOrSaca); // HDW_SACA || HDW_BERT)
        menu.findItem(R.id.nav_copy_stack).setEnabled(uRun && bStackCEnable);
        menu.findItem(R.id.nav_paste_stack).setEnabled(uRun && bStackPEnable);
        menu.findItem(R.id.nav_reset_calculator).setEnabled(uRun);
        menu.findItem(R.id.nav_backup_save).setEnabled(uRun);
        menu.findItem(R.id.nav_backup_restore).setEnabled(uRun && isBackup);
        menu.findItem(R.id.nav_backup_delete).setEnabled(uRun && isBackup);
        menu.findItem(R.id.nav_change_kml_script).setEnabled(uRun);
        menu.findItem(R.id.nav_rotate_calculator).setVisible(uRun && calculatorOrientation.canRotate());
        menu.findItem(R.id.nav_show_kml_script_compilation_result).setEnabled(uRun);
        menu.findItem(R.id.nav_virtual_keyboard).setEnabled(uRun);
        menu.findItem(R.id.nav_macro_record).setEnabled(uRun && nMacroState == 0 /* MACRO_OFF */);
        menu.findItem(R.id.nav_macro_play).setEnabled(uRun && nMacroState == 0 /* MACRO_OFF */);
        menu.findItem(R.id.nav_macro_stop).setEnabled(uRun && nMacroState != 0 /* MACRO_OFF */);
        menu.findItem(R.id.nav_debugger).setEnabled(uRun);
    }

	private void loadKMLFolder() {
		kmlFolderUseDefault = settings.getBoolean("settings_kml_default", true);
		if (!kmlFolderUseDefault) {
			kmlFolderURL = settings.getString("settings_kml_folder", "");
			// https://github.com/googlesamples/android-DirectorySelection
			// https://stackoverflow.com/questions/44185477/intent-action-open-document-tree-doesnt-seem-to-return-a-real-path-to-drive/44185706
			// https://stackoverflow.com/questions/26744842/how-to-use-the-new-sd-card-access-api-presented-for-android-5-0-lollipop
		}
		kmlFolderChange = true;
	}

	private void changeKMLFolder(String url) {
		if(url == null || url.startsWith("assets/") || url.startsWith(BundledSkins.root(this))) {
			if(!kmlFolderUseDefault)
				kmlFolderChange = true;
			kmlFolderUseDefault = true;
			settings.putBoolean("settings_kml_default", true);
		} else {
			if(kmlFolderUseDefault || !url.equals(kmlFolderURL))
				kmlFolderChange = true;
			kmlFolderUseDefault = false;
			kmlFolderURL = url;
			settings.putBoolean("settings_kml_default", false);
			settings.putString("settings_kml_folder", kmlFolderURL);
		}
	}

    static class KMLScriptItem {
        public String filename;
	    public String folder;
        public String title;
        public String model;
        String rom;
        String firmware;
        String[] dependencies;
        boolean photo;
    }
    ArrayList<KMLScriptItem> kmlScripts;
    private void extractKMLScripts() {
        if (kmlScripts != null && !kmlFolderChange) return;
        kmlFolderChange = false;
        kmlScripts = new ArrayList<>();
        if (kmlFolderUseDefault) {
            try {
                BundledSkins.list(this, this, false, kmlScripts);
                BundledSkins.list(this, BundledSkins.photo(this), true, kmlScripts);
                if (!NativeLib.isDocumentAvailable()) BundledSkins.removeOld(new File(BundledSkins.root(this)), kmlScripts);
            } catch (IOException e) {
                showAlert(e.getMessage());
            }
        } else {
            listCustomSkins();
        }
        Collections.sort(kmlScripts, (lhs, rhs) -> lhs.title.compareTo(rhs.title));
    }

    private void listCustomSkins() {
        Map<String, DocumentFile> files = documents.children(this, kmlFolderURL);
        KmlMetadata.Source source = name -> {
            DocumentFile file = files.get(name);
            return file == null ? null : getContentResolver().openInputStream(file.getUri());
        };
        for (Map.Entry<String, DocumentFile> entry : files.entrySet()) {
            if (!kmlMimeType.equals(entry.getValue().getType())) continue;
            String name = entry.getKey();
            try {
                KmlMetadata data = KmlMetadata.read(name, source);
                if (data == null) {
                    Log.w(TAG, "Skipping incomplete KML: " + name);
                    continue;
                }
                KMLScriptItem item = new KMLScriptItem();
                item.filename = name;
                item.folder = kmlFolderURL;
                item.title = data.title;
                item.model = data.model;
                item.rom = data.rom;
                kmlScripts.add(item);
            } catch (IOException | SecurityException e) {
                Log.w(TAG, "Could not read KML: " + name, e);
            }
        }
    }

    private Runnable fileSaveAsCallback = null;
    private void ensureDocumentSaved(Runnable continueCallback) {
        ensureDocumentSaved(continueCallback, false, false);
    }
    private void ensureDocumentSaved(Runnable continueCallback, boolean forceRequest) {
        ensureDocumentSaved(continueCallback, forceRequest, false);
    }
    private void ensureDocumentSaved(Runnable continueCallback, boolean forceRequest, boolean simpleSave) {
        if(NativeLib.isDocumentAvailable()) {
            String currentFilename = NativeLib.getCurrentFilename();
            boolean hasFilename = (currentFilename != null && currentFilename.length() > 0);
            // The calculator only goes when its file shows what was saved.
            Runnable whenSeen = continueCallback == null ? null : () -> org.emulator.calculator.NotSeen.before(this, this,
                    continueCallback, () -> ensureDocumentSaved(continueCallback, forceRequest, true));

            DialogInterface.OnClickListener onClickListener = org.emulator.calculator.OpenCalculator.only(this, (dialog, which) -> {
                if (which == DialogInterface.BUTTON_POSITIVE) {
                    if (hasFilename) {
                        saveDocument(null, whenSeen);
                    } else {
                        fileSaveAsCallback = whenSeen;
                        OnFileSaveAs();
                    }
                } else if (which == DialogInterface.BUTTON_NEGATIVE) {
                    if(continueCallback != null)
                        whenFlashSaved(continueCallback);       // it is a file of its own
                }
            });

            if(simpleSave || (!forceRequest && hasFilename && settings.getBoolean("settings_autosave", true))) {
                onClickListener.onClick(null, DialogInterface.BUTTON_POSITIVE);
            } else {
                new AlertDialog.Builder(this)
                        .setMessage(getString(R.string.message_do_you_want_to_save))
                        .setPositiveButton(getString(R.string.message_yes), onClickListener)
                        .setNegativeButton(getString(R.string.message_no), onClickListener)
                        .show();
            }
        } else if(continueCallback != null)
            continueCallback.run();
    }

    private void OnFileNew() {
        ensureDocumentSaved(() -> showKMLPicker(false) );
    }

    private boolean prepareSkin(KMLScriptItem item) {
        try {
            BundledSkins.prepare(this, item);
            return true;
        } catch (IOException e) {
            showAlert(e.getMessage());
            return false;
        }
    }

    private AlertDialog picker;
    private boolean pickerChangesSkin;
    private final android.content.BroadcastReceiver packageChanges = new android.content.BroadcastReceiver() {
        @Override public void onReceive(Context context, Intent intent) {
            if (intent.getData() == null || !BundledSkins.PHOTO.equals(intent.getData().getSchemeSpecificPart())) return;
            kmlFolderChange = true;
            if (picker != null && picker.isShowing() && kmlFolderUseDefault) {
                picker.dismiss();
                showKMLPicker(pickerChangesSkin);
            }
        }
    };

    @Override public void onConfigurationChanged(@NonNull Configuration config) {
        super.onConfigurationChanged(config);
        calculatorOrientation.apply(config);
    }

    private void closeCurrentDocument() {
        dismissCardWarning();
        documentId++;
        NativeLib.onFileClose();
    }

    private void newFileFromKML(String kmlScriptFilename, String kmlScriptFolder, boolean prompt) {
	    // Eventually, close the previous state file
	    closeCurrentDocument();
	    showCalculatorView(false);
	    displayFilename("");

	    // Reset the embedded settings to the common settings
	    settings.setIsDefaultSettings(false);
	    settings.clearEmbeddedStateSettings();
        // Only the new calculator gets the standard Port 1 card.
        settings.putBoolean("settings_port1en", true);
        settings.putBoolean("settings_port1wr", true);

	    // Update the Emu VM with the new settings
	    updateFromPreferences(null, false);

	    // Create a new genuine state file
	    int result = NativeLib.onFileNew(kmlScriptFilename, kmlScriptFolder);
        if(result > 0) {
            showCalculatorView(true);
            displayFilename("");
            showKMLLog();
            if(kmlScriptFolder != null) {
	            // Note: kmlScriptFolder should be equal to kmlFolderURL!
	            // We keep the global settings_kml_folder distinct from embedded settings_kml_folder_embedded.
	            settings.putString("settings_kml_folder_embedded", kmlScriptFolder);
            }
            // now that the settings name the folder of its faceplate
            FailedSave.keepUnsaved(this);
            if (prompt) suggestToSaveNewFile();
        } else
            showKMLLogForce();
        updateNavigationDrawerItems();
    }

    private void suggestToSaveNewFile() {
        new AlertDialog.Builder(this)
                .setMessage(getString(R.string.message_save_new_file))
                .setPositiveButton(android.R.string.yes, (dialog, which) -> OnFileSaveAs())
                .setNegativeButton(android.R.string.no, (dialog, which) -> {})
                .show();
    }

    private void OnFileOpen() {
        ensureDocumentSaved(() -> {
            Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
            intent.addCategory(Intent.CATEGORY_OPENABLE);
            intent.setType("*/*");
            intent.putExtra(Intent.EXTRA_TITLE, getString(R.string.f48_filename) + "-state.e48");
            startActivityForResult(intent, INTENT_GETOPENFILENAME);
        });
    }
    private void OnFileSave() {
        ensureDocumentSaved(null, false, true);
    }
    private void OnFileSaveAs() {
        if (!pendingSaveAs.begin(this) || port2CardFailed()) {
            pendingSaveAs.cancel();
            fileSaveAsCallback = null;
            return;
        }
        Intent intent = new Intent(Intent.ACTION_CREATE_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("*/*");
        int model = NativeLib.getCurrentModel();
        String emuXX = getString(R.string.f48_filename);
        String filename = emuXX + "-state.e48";
        switch (model) {
            case 'S': //HP48SX
                filename = emuXX + "-state-48sx.e48";
                break;
            case 'G': //HP48GX
                filename = emuXX + "-state-48gx.e48";
                break;
            case '6': //HP38G 64K RAM
            case 'A': //HP38G 32K RAM
                filename = emuXX + "-state.e38";
                break;
            case 'E': // HP39G/(HP39G+/HP39GS)/HP40G/HP40GS
	        case 'P': // HP39G+/HP39GS
                filename = emuXX + "-state.e39";
                break;
            case '2': // HP48GII
                filename = emuXX + "-state-48gii.e49";
                break;
            case 'Q': // HP49G+/HP50G
                filename = emuXX + "-state-50g.e49";
                break;
            case 'X': // HP49G
                filename = emuXX + "-state-49g.e49";
                break;
        }
        intent.putExtra(Intent.EXTRA_TITLE, filename);
	    saveWhenLaunchingActivity = false;
        startActivityForResult(intent, INTENT_GETSAVEFILENAME);
    }
    private void OnFileClose() {
        ensureDocumentSaved(() -> {
            closeCurrentDocument();
	        settings.setIsDefaultSettings(true);
	        settings.clearEmbeddedStateSettings();
            showCalculatorView(false);
            saveLastDocument("");
            updateNavigationDrawerItems();
            displayFilename("");
            if(drawer != null) {
                new Handler().postDelayed(() -> drawer.openDrawer(GravityCompat.START), 300);
            }
        }, true);
    }

    private void OnSettings() {
        dismissCardWarning();
	    SettingsFragment settingsFragment = new SettingsFragment();
	    applySettingsOf(settingsFragment);
	    settingsFragment.show(getSupportFragmentManager(), "SettingsFragment");
    }

    /** Also for settings that were open when Android made this screen again. */
    void applySettingsOf(SettingsFragment settingsFragment) {
        long editing = documentId;
	    settingsFragment.registerOnSettingsKeyChangedListener(settingsKeyChanged -> {
            settingsFragment.unregisterOnSettingsKeyChangedListener();
            if (editing != documentId || !org.emulator.calculator.EngineOwner.isOwner(this)) return;
		    HashSet<String> changedKeysCleaned = new HashSet<>();
		    for (String key : settingsKeyChanged) {
			    if(debug) Log.d(TAG, "ChangedKey): " + key);
			    switch (key) {
				    case "settings_port1en":
				    case "settings_port1wr":
				    case "settings_port2en":
				    case "settings_port2wr":
				    case "settings_port2load":
                        // Both ports are handled together after the other settings.
					    break;
				    default:
					    changedKeysCleaned.add(key);
					    break;
			    }
		    }
		    for (String key : changedKeysCleaned) {
			    updateFromPreferences(key, true);
		    }
            applyCards(settingsFragment.cards, false);
	    });
    }

    private AlertDialog cardWarning;
    private int cardRequest;

    private void dismissCardWarning() {
        cardRequest++;
        if (cardWarning != null) cardWarning.dismiss();
        cardWarning = null;
    }

    private void applyCards(CardSettings cards, boolean confirmed) {
        tryCards(cards, confirmed, ++cardRequest, android.os.SystemClock.uptimeMillis() + 5000, true);
    }

    private void tryCards(CardSettings cards, boolean confirmed, int request, long deadline, boolean begin) {
        if (request != cardRequest || !org.emulator.calculator.EngineOwner.isOwner(this)) return;
        if (android.os.SystemClock.uptimeMillis() >= deadline) {
            showAlert(getString(R.string.f48_card_busy), true);
            return;
        }
        int first = cards.change(settings, 1), second = cards.change(settings, 2);
        int result = (first < 0 && second < 0) || settings.getIsDefaultSettings()
                ? 0 : NativeLib.changeCards(first, second, cards.file(), confirmed, begin);
        if (result == 0) {
            cards.store(settings);
        } else if (result == -2) {
            new Handler(getMainLooper()).postDelayed(() -> tryCards(cards, confirmed, request, deadline, false), 50);
        } else if (result < 0) {
            showAlert(getString(R.string.f48_card_change_failed), true);
        } else {
            dismissCardWarning();
            cardWarning = new AlertDialog.Builder(this)
                    .setMessage(R.string.f48_card_warning)
                    .setPositiveButton(R.string.f48_change_card, (dialog, which) -> {
                        if (dialog == cardWarning && org.emulator.calculator.EngineOwner.isOwner(this))
                            applyCards(cards, true);
                    })
                    .setNegativeButton(android.R.string.cancel, null)
                    .setOnDismissListener(dialog -> { if (dialog == cardWarning) cardWarning = null; })
                    .show();
            Button cancel = cardWarning.getButton(DialogInterface.BUTTON_NEGATIVE);
            cancel.setFocusableInTouchMode(true);
            cancel.requestFocus();
        }
    }

    private void openDocument() {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("*/*");
        intent.putExtra(Intent.EXTRA_TITLE, getString(R.string.f48_filename) + "-object.hp");
        startActivityForResult(intent, INTENT_OBJECT_LOAD);
    }

    private void OnObjectLoad() {
        if(settings.getBoolean("settings_objectloadwarning", true)) {
            DialogInterface.OnClickListener onClickListener = org.emulator.calculator.OpenCalculator.only(this, (dialog, which) -> {
                if (which == DialogInterface.BUTTON_NEGATIVE)
                    settings.putBoolean("settings_objectloadwarning", false);
                openDocument();
            });
            new AlertDialog.Builder(this)
                    .setMessage(getString(R.string.message_object_load))
                    .setPositiveButton(R.string.message_yes, onClickListener)
                    .setNegativeButton(R.string.message_no, onClickListener)
                    .show();
        } else
            openDocument();
    }
    private void SaveObject() {
        Intent intent = new Intent(Intent.ACTION_CREATE_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("*/*");
        intent.putExtra(Intent.EXTRA_TITLE, getString(R.string.f48_filename) + "-object.hp");
        startActivityForResult(intent, INTENT_OBJECT_SAVE);
    }
    private void OnObjectSave() {
        int model = NativeLib.getCurrentModel();
        if(model == 'L'     // HP32S    # Leonardo
		|| model == 'N'     // HP32SII  # Nardo
        || model == 'D') {  // HP42S    # Davinci
            final String[] objectsToSave = NativeLib.getObjectsToSave();
            objectsToSaveItemChecked = new boolean[objectsToSave.length];
            new AlertDialog.Builder(MainActivity.this)
                    .setTitle(getResources().getString(R.string.f48_message_object_save_program))
                    .setMultiChoiceItems(objectsToSave, null, (dialog, which, isChecked) -> objectsToSaveItemChecked[which] = isChecked).setPositiveButton("OK", org.emulator.calculator.OpenCalculator.only(this, (dialog, id) -> {
                        //NativeLib.onObjectSave(url);
                        SaveObject();
                    })).setNegativeButton("Cancel", (dialog, id) -> objectsToSaveItemChecked = null).show();
        } else
            SaveObject(); // Others calculators
    }
    
    private void OnViewCopyFullscreen() {
        Bitmap bitmapScreen = mainScreenView.getBitmap();
        if(bitmapScreen == null)
            return;
        String imageFilename = getString(R.string.f48_filename) + "-" + new SimpleDateFormat("yyyy-MM-dd_HH-mm-ss", Locale.US).format(new Date());
        try {
            File storagePath = new File(this.getExternalCacheDir(), "");
            File imageFile = File.createTempFile(imageFilename, ".png", storagePath);
            FileOutputStream fileOutputStream = new FileOutputStream(imageFile);
            bitmapScreen.compress(Bitmap.CompressFormat.PNG, 90, fileOutputStream);
            fileOutputStream.close();

	        String subject = getString(R.string.message_screenshot);
	        Intent intent = new Intent(Intent.ACTION_SEND);
	        intent.setFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
	        intent.putExtra(Intent.EXTRA_SUBJECT, subject);
	        intent.putExtra(Intent.EXTRA_TITLE, subject);
	        intent.setFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
	        intent.putExtra(Intent.EXTRA_STREAM, FileProvider.getUriForFile(this,this.getPackageName() + ".provider", imageFile));
	        intent.setType("image/png");
//	        intent.setDataAndType(FileProvider.getUriForFile(this,this.getPackageName() + ".provider", imageFile), "image/png");
	        startActivity(Intent.createChooser(intent, getString(R.string.message_share_screenshot)));
        } catch (Exception e) {
            e.printStackTrace();
            showAlert(e.getMessage());
        }
    }
    private void OnViewCopy() {
        int width = NativeLib.getScreenWidth();
        int height = NativeLib.getScreenHeight();
        Bitmap bitmapScreen = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888);
        bitmapScreen.eraseColor(Color.BLACK);

        NativeLib.onViewCopy(bitmapScreen);

        String imageFilename = getString(R.string.f48_filename) + "-" + new SimpleDateFormat("yyyy-MM-dd_HH-mm-ss", Locale.US).format(new Date());
        try {
            File storagePath = new File(this.getExternalCacheDir(), "");
            File imageFile = File.createTempFile(imageFilename, ".png", storagePath);
            FileOutputStream fileOutputStream = new FileOutputStream(imageFile);
            bitmapScreen.compress(Bitmap.CompressFormat.PNG, 90, fileOutputStream);
            fileOutputStream.close();

	        String subject = getString(R.string.message_screenshot);
	        Intent intent = new Intent(Intent.ACTION_SEND);
	        intent.setFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
	        intent.putExtra(Intent.EXTRA_SUBJECT, subject);
	        intent.putExtra(Intent.EXTRA_TITLE, subject);
	        intent.setFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
	        intent.putExtra(Intent.EXTRA_STREAM, FileProvider.getUriForFile(this,this.getPackageName() + ".provider", imageFile));
	        intent.setType("image/png");
//	        intent.setDataAndType(FileProvider.getUriForFile(this,this.getPackageName() + ".provider", imageFile), "image/png");
	        startActivity(Intent.createChooser(intent, getString(R.string.message_share_screenshot)));
        } catch (Exception e) {
            e.printStackTrace();
            showAlert(e.getMessage());
        }
    }
	private void OnStackCopyVisible() {
		NativeLib.onStackCopyVisible();
	}
    private void OnStackCopy() {
        NativeLib.onStackCopy();
    }
    private void OnStackPaste() {
        if (NativeLib.isDocumentAvailable()) org.emulator.calculator.StackPaste.paste(this, clipboardPasteText());
    }
    private void OnViewReset() {
        DialogInterface.OnClickListener onClickListener = org.emulator.calculator.OpenCalculator.only(this, (dialog, which) -> {
            if (which == DialogInterface.BUTTON_POSITIVE) {
                NativeLib.onViewReset();
            }
        });
        new AlertDialog.Builder(this)
                .setMessage(getString(R.string.message_press_reset))
                .setPositiveButton(getString(R.string.message_yes), onClickListener)
                .setNegativeButton(getString(R.string.message_no), onClickListener)
                .show();
    }
    private void OnBackupSave() {
        NativeLib.onBackupSave();
        updateNavigationDrawerItems();
    }
    private void OnBackupRestore() {
        org.emulator.calculator.OpenCalculator.confirmRestore(this, this::restoreBackup);
    }
    private void restoreBackup() {
        whenFlashSaved(() -> {
            if (NativeLib.restoreBackup()) {
                displayFilename("");
                FailedSave.keepUnsaved(this);
                String flash = settings.getString("settings_flash_port2", null);
                if (flash != null && !flash.isEmpty()) showAlert(getString(R.string.f48_backup_without_flash));
            }
            updateNavigationDrawerItems();
        });
    }
    private void OnBackupDelete() {
        NativeLib.onBackupDelete();
        updateNavigationDrawerItems();
    }
    private void OnViewScript() {
        if (NativeLib.getState() != 0 /*SM_RUN*/) {
            showAlert(getString(R.string.message_change_kml));
            return;
        }

        showKMLPicker(true);
    }

    private void OnViewPrinter() {
        if (sidePanel.show(org.emulator.calculator.SidePanel.PRINTER)) return;
        fragmentPrinterSimulator.show(getSupportFragmentManager(), "PrinterSimulatorFragment");
    }

    private void OnToggleVirtualKeyboard() {
        if (mainScreenView != null) {
            mainScreenView.toggleSoftKeyboard();
        }
    }

    private void OnToolDebug() {
        if (NativeLib.isDocumentAvailable()) {
            org.emulator.calculator.DebuggerFragment.show(getSupportFragmentManager());
        }
    }

    private void showKMLPicker(boolean changeKML) {
        extractKMLScripts();

        ArrayList<KMLScriptItem> kmlScriptsForCurrentModel;
        if(changeKML) {
            kmlScriptsForCurrentModel = new ArrayList<>();
            char m = (char) NativeLib.getCurrentModel();
            String currentTitle = null;   // the script of the open calculator, when it is in the list
            String currentFile = KmlChoice.fileName(NativeLib.getCurrentKml());
            for (KMLScriptItem item : kmlScripts) if (item.filename.equals(currentFile)) currentTitle = item.title;
            for (int i = 0; i < kmlScripts.size(); i++) {
                KMLScriptItem kmlScriptItem = kmlScripts.get(i);
                if (kmlScriptItem.model.charAt(0) == m && KmlChoice.sameCalculator(currentTitle, kmlScriptItem.title))
                    kmlScriptsForCurrentModel.add(kmlScriptItem);
            }
        } else
            kmlScriptsForCurrentModel = kmlScripts;

        // The one app has a package name of its own: these conditions named the stand-alone Emu48+ app
        boolean showDefaultKMLScriptFolderItem = !kmlFolderUseDefault;
        int lastIndex = kmlScriptsForCurrentModel.size();
        String[] kmlScriptTitles = new String[lastIndex + (showDefaultKMLScriptFolderItem ? 2 : 1)];
        for (int i = 0; i < kmlScriptsForCurrentModel.size(); i++)
            kmlScriptTitles[i] = kmlScriptsForCurrentModel.get(i).title;
        kmlScriptTitles[lastIndex] = getResources().getString(R.string.load_custom_kml);
        if(showDefaultKMLScriptFolderItem)
            kmlScriptTitles[lastIndex + 1] = getResources().getString(R.string.load_default_kml);
        pickerChangesSkin = changeKML;
        picker = new AlertDialog.Builder(MainActivity.this)
                .setTitle(getResources().getString(kmlFolderUseDefault ? R.string.pick_default_calculator : R.string.pick_custom_calculator))
                .setItems(kmlScriptTitles, org.emulator.calculator.OpenCalculator.only(this, changeKML, (dialog, which) -> {
                    if(which == lastIndex) {
                    	// [Select a Custom KML script folder...]
                        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.LOLLIPOP) { // < API 21
                            new AlertDialog.Builder(MainActivity.this)
                                    .setTitle(getString(R.string.message_kml_folder_selection_need_api_lollipop))
                                    .setMessage(getString(R.string.message_kml_folder_selection_need_api_lollipop_description))
                                    .setPositiveButton(android.R.string.ok, (dialog1, which1) -> {
                                    }).show();
                        } else {
                            Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
                            startActivityForResult(intent, changeKML ? INTENT_PICK_KML_FOLDER_FOR_CHANGING : INTENT_PICK_KML_FOLDER_FOR_NEW_FILE);
                        }
                    } else if(which == lastIndex + 1) {
                        // [Default KML script folder]
                        changeKMLFolder(null);
                        if(changeKML)
                            OnViewScript();
                        else
                            OnFileNew();
                    } else {
                    	// We choose a calculator name from the list.
	                    KMLScriptItem scriptItem = kmlScriptsForCurrentModel.get(which);
                        if (!prepareSkin(scriptItem)) return;
                        if(changeKML) {
                        	// Optionally load the flash ROM for HP49
	                        loadFlashForFace();
	                        // We only change the KML script here.
                            int result = NativeLib.onViewScript(scriptItem.filename, scriptItem.folder);
                            if (result != 0) {
                                String activeFolder = NativeLib.getEmuDirectory();
                                changeKMLFolder(activeFolder);
                                settings.putString("settings_kml_folder_embedded", activeFolder);
                                orientCurrentFace();
                            } else {
                                showCalculatorView(false);
                            }
                            if (result > 0) {
                                displayKMLTitle();
                                showKMLLog();
                                // An app that is killed in front never gets to onPause.
                                UnsavedState.keep(this);
                            } else {
                                showKMLLogForce();
                            }
                            updateNavigationDrawerItems();
                        } else
	                        // We create a new calculator with a specific KML script.
                            newFileFromKML(scriptItem.filename, scriptItem.folder, true);
                    }
                })).show();
    }

	private void OnManageFlashROM() {
    	//TODO Before loading a new flash, save the current flash ROM by closing the current Document and then opening it again!
		//  -> IT IS POSSIBLE WITH UNMAPROM/MAPROM
		//      -> Already done for Create because an unmap is done before (in KillKML)
		//      -> Already done for Load because an unmap is done before (in KillKML)
		//      -> Already done for Load because an unmap is done before (in KillKML)
		//    For Close OK
		//    For Save / Save As... ?
    	String currentFlashPort2Url =  settings.getString("settings_flash_port2", null);
		AlertDialog.Builder dialogBuilder = new AlertDialog.Builder(MainActivity.this);
		LayoutInflater inflater = this.getLayoutInflater();
		View dialogView = inflater.inflate(R.layout.alert_manage_flash_rom, null);
		Button buttonFlashROMCreate = dialogView.findViewById(R.id.buttonFlashROMCreate);
		Button buttonFlashROMLoad = dialogView.findViewById(R.id.buttonFlashROMLoad);
		Button buttonFlashROMReset = dialogView.findViewById(R.id.buttonFlashROMReset);
		Button buttonFlashROMCancel = dialogView.findViewById(R.id.buttonFlashROMCancel);
		dialogBuilder.setView(dialogView);
		dialogBuilder.setTitle(getResources().getString(R.string.nav_manage_flash_rom));
		AlertDialog alertDialog = dialogBuilder.show();
		buttonFlashROMCreate.setOnClickListener(v -> {
			alertDialog.dismiss();
			whenFlashSaved(() -> {
			// Save the current Flash ROM
			Intent intent = new Intent(Intent.ACTION_CREATE_DOCUMENT);
			intent.addCategory(Intent.CATEGORY_OPENABLE);
			intent.setType("*/*");
			intent.putExtra(Intent.EXTRA_TITLE, "FlashROM.49g");
			startActivityForResult(intent, INTENT_CREATE_FLASH_ROM);
			});
		});
		buttonFlashROMLoad.setOnClickListener(v -> {
			Runnable flashROMLoad = () -> {
				// Load a Flash ROM
				Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
				intent.addCategory(Intent.CATEGORY_OPENABLE);
				intent.setType("*/*");
				intent.putExtra(Intent.EXTRA_TITLE, "rom.49g");
				startActivityForResult(intent, INTENT_LOAD_FLASH_ROM);
			};
			if(currentFlashPort2Url != null && !currentFlashPort2Url.isEmpty())
				new AlertDialog.Builder(this)
						.setTitle(getString(R.string.alert_losing_flash_rom_title))
						.setMessage(getString(R.string.alert_losing_flash_rom_message))
						.setPositiveButton(android.R.string.yes, org.emulator.calculator.OpenCalculator.only(this, (dialog, which) -> whenFlashSaved(flashROMLoad)))
						.setNegativeButton(android.R.string.no, (dialog, which) -> {})
						.show();
			else
				flashROMLoad.run();
			alertDialog.dismiss();
		});
		buttonFlashROMReset.setOnClickListener(v -> {
			alertDialog.dismiss();
			resetToDefaultWhenSaved();
		});
		buttonFlashROMCancel.setOnClickListener(v -> {
			// Cancel the alert dialog.
			alertDialog.dismiss();
		});
	}

	private void resetToDefaultWhenSaved() {
		whenFlashSaved(this::resetToDefaultKMLFlashROM);
	}

	private void resetToDefaultKMLFlashROM() {
		// Reset to default Flash ROM from the KML file
		settings.putString("settings_flash_port2", null);
		String kmlFilename = NativeLib.getCurrentKml();
		if(!kmlFilename.isEmpty()) {
			String kmlFolder = NativeLib.getEmuDirectory();
			// Reset the flashROM
			NativeLib.onLoadFlashROM("");
			// Load the KML file again. TODO If it goes wrong, we are lost.
			int result = NativeLib.onViewScript(kmlFilename, kmlFolder);
			if (result > 0) {
				orientCurrentFace();
				displayKMLTitle();
				displayFilename(NativeLib.getCurrentFilename());
				//showKMLLog();
			} else
				showKMLLogForce();
			updateNavigationDrawerItems();
		}
	}

    private void OnMacroRecord() {
        Intent intent = new Intent(Intent.ACTION_CREATE_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("*/*");
        intent.putExtra(Intent.EXTRA_TITLE, getString(R.string.f48_filename) + "-macro.mac");
        startActivityForResult(intent, INTENT_MACRO_SAVE);
    }

    private void OnMacroPlay() {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("*/*");
        intent.putExtra(Intent.EXTRA_TITLE, getString(R.string.f48_filename) + "-macro.mac");
        startActivityForResult(intent, INTENT_MACRO_LOAD);
    }

    private void OnMacroStop() {
        runOnUiThread(() -> {
            NativeLib.onToolMacroStop();
            updateNavigationDrawerItems();
        });
    }

    private void OnTopics() {
	    new InfoWebFragment().show(getSupportFragmentManager(), "InfoWebFragment");
    }
    private void OnAbout() {
	    new InfoFragment().show(getSupportFragmentManager(), "InfoFragment");
    }

    @Override
    public void startActivityForResult(Intent intent, int requestCode, @Nullable Bundle options) {
        requests.begin(this, requestCode, !pendingSaveAs.pending());     // Save As has made its own copy
        super.startActivityForResult(intent, requestCode, options);
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, @Nullable Intent data) {
        if (org.emulator.calculator.KeptCalculator.onActivityResult(this, requestCode, resultCode, data)) {
            super.onActivityResult(requestCode, resultCode, data);
            return;
        }
        boolean opens = requestCode == INTENT_GETOPENFILENAME || requestCode == INTENT_PORT2LOAD
                || requestCode >= INTENT_PICK_KML_FOLDER_FOR_NEW_FILE && requestCode <= INTENT_PICK_KML_FOLDER_FOR_KML_NOT_FOUND;
        if (requestCode != INTENT_SAVE_FLASH_ROM && !(requestCode == INTENT_SAVE_CARD && cardAside != null) && requests.isTooLate(this, requestCode, resultCode, opens)) onAnswer(requestCode, Activity.RESULT_CANCELED, null);
        else onAnswer(requestCode, resultCode, data);
    }

    private void onAnswer(int requestCode, int resultCode, @Nullable Intent data) {
        if (requestCode == INTENT_GETSAVEFILENAME && !pendingSaveAs.finish(this)) {
            saveWhenLaunchingActivity = true;
            fileSaveAsCallback = null;
            super.onActivityResult(requestCode, resultCode, data);
            return;
        }
        if(resultCode == Activity.RESULT_OK && data != null) {
            Uri uri = data.getData();
            String url = null;
            if (uri != null)
                url = uri.toString();
            if (url != null) {
                final String address = url;
                switch (requestCode) {
                    case INTENT_GETOPENFILENAME: {
                    	if(debug) Log.d(TAG, "onActivityResult INTENT_GETOPENFILENAME " + url);
	                    // FileOpen from the "Open..." menu.
                        if (org.emulator.calculator.StateKind.isForThisFamily(this, url, data))
                            org.emulator.calculator.NotSeen.before(this, this, () -> onFileOpen(address, data, null), null);
                        break;
                    }
                    case INTENT_GETSAVEFILENAME: {
                    	if(debug) Log.d(TAG, "onActivityResult INTENT_GETSAVEFILENAME " + url);
                        Runnable next = fileSaveAsCallback;
                        fileSaveAsCallback = null;
                        saveDocument(data, next);
                        break;
                    }
                    case INTENT_OBJECT_LOAD: {
                    	if(debug) Log.d(TAG, "onActivityResult INTENT_OBJECT_LOAD " + url);
                        if (NativeLib.isDocumentAvailable()) NativeLib.onObjectLoad(url);
                        break;
                    }
                    case INTENT_OBJECT_SAVE: {
                    	if(debug) Log.d(TAG, "onActivityResult INTENT_OBJECT_SAVE " + url);
                        if (NativeLib.isDocumentAvailable()) NativeLib.onObjectSave(url, objectsToSaveItemChecked);
                        objectsToSaveItemChecked = null;
                        break;
                    }
	                case INTENT_PORT2LOAD: {
		                if(debug) Log.d(TAG, "onActivityResult INTENT_PORT2LOAD " + url);
		                //TODO Duplicate code in SettingsFragment!
		                settings.putString("settings_port2load", url);
		                Utils.makeUriPersistable(this, data, uri);

		                if(urlToOpenInIntentPort2Load != null) {
			                onFileOpenNative(urlToOpenInIntentPort2Load, kmlScriptFolderInIntentPort2Load);
			                urlToOpenInIntentPort2Load = null;
			                kmlScriptFolderInIntentPort2Load = null;
		                }
		                break;
	                }
                    case INTENT_PICK_KML_FOLDER_FOR_NEW_FILE:
                    case INTENT_PICK_KML_FOLDER_FOR_CHANGING:
                    case INTENT_PICK_KML_FOLDER_FOR_SECURITY:
	                case INTENT_PICK_KML_FOLDER_FOR_KML_NOT_FOUND:
                    {
                    	if(debug) Log.d(TAG, "onActivityResult INTENT_PICK_KML_FOLDER_X " + url);
	                    changeKMLFolder(url);
                        Utils.makeUriPersistableReadOnly(this, data, uri);

                        switch (requestCode) {
                            case INTENT_PICK_KML_FOLDER_FOR_NEW_FILE:
                                OnFileNew();
                                break;
                            case INTENT_PICK_KML_FOLDER_FOR_CHANGING:
                                OnViewScript();
                                break;
	                        case INTENT_PICK_KML_FOLDER_FOR_SECURITY:
	                        case INTENT_PICK_KML_FOLDER_FOR_KML_NOT_FOUND:
	                        	if(intentPickKmlFolderForUrlToOpen != null)
			                        onFileOpen(intentPickKmlFolderForUrlToOpen, null, url);
		                        else
			                        new AlertDialog.Builder(this)
					                        .setTitle(getString(R.string.message_open_security_retry))
					                        .setMessage(getString(R.string.message_open_security_retry_description))
					                        .setPositiveButton(android.R.string.ok, (dialog, which) -> {
					                        }).show();
		                        break;
                        }
                        break;
                    }
                    case INTENT_MACRO_LOAD: {
                    	if(debug) Log.d(TAG, "onActivityResult INTENT_MACRO_LOAD " + url);
                        NativeLib.onToolMacroPlay(url);
                        updateNavigationDrawerItems();
                        break;
                    }
                    case INTENT_MACRO_SAVE: {
                    	if(debug) Log.d(TAG, "onActivityResult INTENT_MACRO_SAVE " + url);
                        NativeLib.onToolMacroNew(url);
                        updateNavigationDrawerItems();
                        break;
                    }
	                case INTENT_CREATE_FLASH_ROM: {
		                if(debug) Log.d(TAG, "onActivityResult INTENT_CREATE_FLASH_ROM " + url);
		                // Offer to load the copy only after both streams have closed successfully.
                        try {
                            DocumentFiles.copyRom(openCurrentRom(), () -> getContentResolver().openOutputStream(uri));
                        } catch (IOException | SecurityException e) {
                            Log.w(TAG, "Cannot create flash ROM", e);
                            showAlert(getString(R.string.message_flash_create_failed));
                            break;
                        }

                        new AlertDialog.Builder(this)
				                .setTitle(getString(R.string.alert_load_new_flash_rom_title))
				                .setPositiveButton(R.string.message_yes, org.emulator.calculator.OpenCalculator.only(this, (dialog, which) ->
				                    loadFlashROM(uri, data)))
				                .setNegativeButton(R.string.message_no, (dialog, which) -> {})
				                .show();
		                break;
	                }
	                case INTENT_LOAD_FLASH_ROM: {
		                if(debug) Log.d(TAG, "onActivityResult INTENT_LOAD_FLASH_ROM " + url);
		                loadFlashROM(uri, data);
		                break;
	                }
	                case INTENT_SAVE_CARD:
		                saveCardAs(uri, data);
		                break;
	                case INTENT_SAVE_FLASH_ROM: {
		                Runnable next = afterFlash;
		                afterFlash = null;
		                saveFlashAs(uri, data, next);
		                break;
	                }
	                default:
                        break;
                }
            }
        } else {
	        // resultCode == Activity.RESULT_CANCELED
	        urlToOpenInIntentPort2Load = null;
	        kmlScriptFolderInIntentPort2Load = null;
        }
	    saveWhenLaunchingActivity = true;
        fileSaveAsCallback = null;
	    super.onActivityResult(requestCode, resultCode, data);
    }

	private void loadFlashROM(Uri uri, Intent intent) {
    	String url = uri != null ? uri.toString() : "";
		if(NativeLib.onLoadFlashROM(url)) {
			if (intent != null) {
				Utils.makeUriPersistable(this, intent, uri);
				flashTold = false;
			}
			settings.putString("settings_flash_port2", url);
		} else {
			// The load failed, reset to the default Flash ROM
			new AlertDialog.Builder(this)
					.setTitle(getString(R.string.alert_load_flash_rom_error_title))
					.setMessage(getString(R.string.alert_load_flash_rom_error_message))
					.setPositiveButton(android.R.string.ok, (dialog, which) -> {})
					.show();

			resetToDefaultKMLFlashROM();
		}
		displayFilename(NativeLib.getCurrentFilename());
	}

    private InputStream openCurrentRom() throws IOException {
        String script = NativeLib.getCurrentKml();
        String folder = NativeLib.getEmuDirectory();
        extractKMLScripts();
        for (KMLScriptItem item : kmlScripts) {
            if (!item.filename.equals(script) || !item.folder.equals(folder)) continue;
            if (item.firmware != null) return getAssets().open("firmware/" + item.firmware);
            DocumentFile rom = documents.children(this, folder).get(item.rom);
            if (rom != null) return getContentResolver().openInputStream(rom.getUri());
            break;
        }
        throw new IOException("Cannot find the ROM for " + script);
    }

	private void saveLastDocument(String url) {
	    settings.putString("lastDocument", url);
	    UnsavedState.discardWhenNoted(this);
	    FailedSave.saved(this);

        if(url != null && !url.isEmpty())
            mruLinkedHashMap.put(url, null);
        navigationView.post(this::updateMRU);
    }

    private void orientCurrentFace() {
        calculatorOrientation.apply(getResources().getConfiguration());
    }

    /** The menu button is white on a dark calculator background and black on a light one. */
    private void colorMenuButton() {
        int background = mainScreenView.getBackgroundColor();
        double luminance = (0.2126 * (background >> 16 & 0xFF) + 0.7152 * (background >> 8 & 0xFF) + 0.0722 * (background & 0xFF)) / 256.0;
        imageButtonMenu.setColorFilter(luminance < 0.5 ? Color.argb(255, 255, 255, 255) : Color.argb(255, 0, 0, 0));
    }

    private void showCalculatorView(boolean show) {
        if(show) {
            orientCurrentFace();
            mainScreenView.setEnablePanAndScale(true);
            mainScreenView.setVisibility(View.VISIBLE);
            colorMenuButton();
            // The calculator takes the keys of a connected keyboard from the start: without the focus they
            // would go to the on-screen keyboard first, or to the menu button.
            mainScreenView.post(mainScreenView::requestFocus);
        } else {
            mainScreenView.setEnablePanAndScale(false);
            mainScreenView.setVisibility(View.GONE);
	        imageButtonMenu.setColorFilter(Utils.getThemedColor(this, android.R.attr.colorForeground));
        }
    }

	private void migrateDeprecatedSettings() {
		if(!settings.hasValue("settings_haptic_feedback_duration") && settings.hasValue("settings_haptic_feedback")) {
			settings.removeValue("settings_haptic_feedback");
			settings.putInt("settings_haptic_feedback_duration", 25);
		}
	}

    /** The calculator that was open, until the file that takes its place is read. */
    private final org.emulator.calculator.PreviousCalculator previous = new org.emulator.calculator.PreviousCalculator();

    private void onFileOpen(String url, Intent intent, String openWithKMLScriptFolder) {
        previous.cancelOpen();

	    // A file that may only be read is opened as a copy, one that cannot be read at all not at all:
	    // the open calculator stays, and the user has been told.
	    String openable = org.emulator.calculator.OpenableFile.of(this, url);
	    if (openable == null) {
		    removeMRU(url);
		    if (mainScreenView.getVisibility() != View.VISIBLE)
			    previous.showAgain(this, kept -> openAfterBackup(kept, null, null), this::showOpenCalculator);
		    return;
	    }
	    if (!openable.equals(url)) {
		    onFileOpen(openable, null, openWithKMLScriptFolder);
		    return;
	    }

    	// Eventually, close the previous state file
        previous.beforeOpen(this, url, () -> openAfterBackup(url, intent, openWithKMLScriptFolder), this::showOpenCalculator);
    }

    /** This activity is new, and the calculator in the engine goes on: another one was not opened. */
    private void showOpenCalculator() {
        if (mainScreenView.getVisibility() == View.VISIBLE || !org.emulator.calculator.EngineOwner.showFaceplateAgain()) return;
        setPort1Settings(NativeLib.getPort1Plugged(), NativeLib.getPort1Writable());
        changeKMLFolder(settings.getString("settings_kml_folder_embedded", null));
        showCalculatorView(true);
        displayFilename(NativeLib.getCurrentFilename());
        updateNavigationDrawerItems();
    }

    private void openAfterBackup(String url, Intent intent, String openWithKMLScriptFolder) {
	    port2CardFailed();
	    closeCurrentDocument();
	    showCalculatorView(false);
	    displayFilename("");
	    intentPickKmlFolderForUrlToOpen = null;

	    // Pre-Load the embedded settings from the end of the classic state file
	    settings.setIsDefaultSettings(false);
	    settings.clearEmbeddedStateSettings();
	    settings.loadFromStateFile(this, url);

	    migrateDeprecatedSettings();

	    if(intent != null)
		    // Make this file persistable to allow a next access to this same file.
		    Utils.makeUriPersistable(this, intent, Uri.parse(url));

	    String kmlScriptFolder;
	    String embeddedKMLScriptFolder = settings.getString("settings_kml_folder_embedded", null);

	    if(openWithKMLScriptFolder != null)
		    kmlScriptFolder = openWithKMLScriptFolder;
	    else
		    kmlScriptFolder = embeddedKMLScriptFolder;

	    if (kmlScriptFolder != null && kmlScriptFolder.startsWith(BundledSkins.root(this))) {
            changeKMLFolder(null);
            extractKMLScripts();
            String id = new File(kmlScriptFolder).getName();
            kmlScriptFolder = null;
            for (KMLScriptItem item : kmlScripts) {
                if (new File(item.folder).getName().equals(id) && prepareSkin(item)) {
                    kmlScriptFolder = item.folder;
                    break;
                }
            }
        }
        if(kmlScriptFolder != null && kmlScriptFolder.startsWith("content://")) {
		    // Change the default KMLFolder to allow getFirstKMLFilenameForType() to find in the specific folder!
		    Uri kmlFolderUri = Uri.parse(kmlScriptFolder);
		    DocumentFile kmlFolderDocumentFile = DocumentFile.fromTreeUri(this, kmlFolderUri);
		    if(kmlFolderDocumentFile != null) {
			    // Check the permission of the folder kmlScriptFolder
			    if (!kmlFolderDocumentFile.canRead()) {
				    // Permission denied, switch to the default asset folder
				    changeKMLFolder(null);
				    kmlScriptFolder = null;
				    showAlert(getString(R.string.message_open_kml_folder_permission_lost), true);
			    } else if (kmlFolderDocumentFile.exists())
				    changeKMLFolder(kmlScriptFolder);
		    } else {
		    	// We are using the API < 21, so we
			    changeKMLFolder(null);
			    kmlScriptFolder = null;
		    }
	    }

	    if(settings.getBoolean("settings_port2en", false)) {
		    // Check if the access to the port2 shared file is still possible.
		    String port2Url = settings.getString("settings_port2load", "");
		    if(port2Url != null && !port2Url.isEmpty()) {
			    Uri port2Uri = Uri.parse(port2Url);
			    DocumentFile port2DocumentFile = DocumentFile.fromSingleUri(this, port2Uri);
			    if (port2DocumentFile == null || !port2DocumentFile.exists()) {
				    String port2Filename = getFilenameFromURL(port2Url);
				    String finalKmlScriptFolder = kmlScriptFolder;
				    new AlertDialog.Builder(this)
					    .setTitle(getString(R.string.message_open_port2_file_not_found))
					    .setMessage(String.format(Locale.US, getString(R.string.message_open_port2_file_not_found_description), port2Filename))
					    .setPositiveButton(android.R.string.ok, (dialog, which) -> {

						    urlToOpenInIntentPort2Load = url;
						    kmlScriptFolderInIntentPort2Load = finalKmlScriptFolder;

						    Intent intentPort2 = new Intent(Intent.ACTION_OPEN_DOCUMENT);
						    intentPort2.addCategory(Intent.CATEGORY_OPENABLE);
						    intentPort2.setType("*/*");
						    intentPort2.putExtra(Intent.EXTRA_TITLE, "shared.bin");
						    saveWhenLaunchingActivity = false;     // the settings may already be those of the file to be opened
						    startActivityForResult(intentPort2, MainActivity.INTENT_PORT2LOAD);
					    }).setNegativeButton(android.R.string.cancel, (dialog, which) -> {
					    	// Deactivate the port2 because it is not reachable.
					        settings.putBoolean("settings_port2en", false);
						    onFileOpenNative(url, finalKmlScriptFolder);
			            }).show();
				    return;
			    }
		    }
	    }

	    onFileOpenNative(url, kmlScriptFolder);
    }

    private BundledSkins.Recovery skinRecovery;

    private void onFileOpenNative(String url, String kmlScriptFolder) {
		// Update the Emu VM with the new settings.
		updateFromPreferences(null, false);

		// Load the genuine state file
        int result;
        skinRecovery = new BundledSkins.Recovery();
        try {
            result = previous.afterFailureOf(this, url) == null ? NativeLib.onFileOpen(url, kmlScriptFolder)
                    : org.emulator.calculator.CardFile.openOther(url, kmlScriptFolder);
        } finally {
            skinRecovery = null;
        }
		if(result > 0) {
			// Copy the port1 settings from the state file to the settings (for the UI).
	        setPort1Settings(NativeLib.getPort1Plugged(), NativeLib.getPort1Writable());
			// State file successfully opened.
            // Recovery may have switched from a custom folder to a bundled skin.
            kmlScriptFolder = NativeLib.getEmuDirectory();
            String currentKml = NativeLib.getCurrentKml();
            if (currentKml.startsWith("document:")) {
                Matcher stored = Pattern.compile("document:([^|]+)\\|(.+)").matcher(currentKml);
                if (stored.matches()) {
                    kmlScriptFolder = stored.group(1);
                    NativeLib.setCurrentKml(stored.group(2));
                }
            }
			settings.putString("settings_kml_folder_embedded", kmlScriptFolder);
			changeKMLFolder(kmlScriptFolder);
	        showCalculatorView(true);
            String name = previous.nameOf(this, url);
            if (!name.equals(url)) NativeLib.setStateFilename(name);
            displayFilename(name);
            if (UnsavedState.isFile(this, url) && pendingSaveAs.pending()) {
                String original = pendingSaveAs.reopened(this);
                if (original != null) {
                    NativeLib.setStateFilename(original);
                    displayFilename(original);
                } else saveWhenLaunchingActivity = true;     // another calculator has taken its place meanwhile
            } else if (!name.isEmpty()) saveLastDocument(name);
            previous.discard(this);
            org.emulator.calculator.OpenableFile.opened(this, url);
	        showKMLLog();
	    } else {
		    // Because the state file failed to load, we switch to the default settings.
		    settings.setIsDefaultSettings(true);
		    settings.clearEmbeddedStateSettings();
		    if(Build.VERSION.SDK_INT >= Build.VERSION_CODES.LOLLIPOP // >= API 21
		    && (result < 0 || kmlScriptFolder == null)) {
			    // If the KML file takes an access denied (-2) or the KML file has not been found (-3) or kmlScriptFolder is null,
			    // we must prompt the use to choose one (after onFileOpen to know the model)!
			    if(result == -2)
				    // For security reason, you must select the folder where are the KML and ROM files and then, reopen this file!
				    new AlertDialog.Builder(this)
						    .setTitle(getString(R.string.message_open_security))
						    .setMessage(getString(R.string.message_open_security_description))
						    .setPositiveButton(android.R.string.ok, (dialog, which) -> {
							    intentPickKmlFolderForUrlToOpen = url;
							    saveWhenLaunchingActivity = false;     // the settings may already be those of the file to be opened
							    startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE), INTENT_PICK_KML_FOLDER_FOR_SECURITY);
						    }).setNegativeButton(android.R.string.cancel, (dialog, which) -> removeMRU(url)).show();
			    else if(result == -3 || kmlScriptFolder == null) {
				    // KML file (or a compatible KML file) has not been found, you must select the folder where are the KML and ROM files and then, reopen this file!
				    String currentKml = NativeLib.getCurrentKml();
						String description;
						if(currentKml != null) {
							if(kmlScriptFolder != null)
								description = String.format(Locale.US, getString(R.string.f48_message_open_kml_not_found_description3), currentKml, kmlScriptFolder);
							else
								description = String.format(Locale.US, getString(R.string.message_open_kml_not_found_description2), currentKml);
						} else
							description = getString(R.string.message_open_kml_not_found_description);
				    new AlertDialog.Builder(this)
						    .setTitle(getString(R.string.message_open_kml_not_found))
						    .setMessage(description)
						    .setPositiveButton(android.R.string.ok, (dialog, which) -> {
							    intentPickKmlFolderForUrlToOpen = url;
							    saveWhenLaunchingActivity = false;     // the settings may already be those of the file to be opened
							    startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE), INTENT_PICK_KML_FOLDER_FOR_KML_NOT_FOUND);
						    }).setNegativeButton(android.R.string.cancel, (dialog, which) -> removeMRU(url)).show();
			    } else
				    removeMRU(url);
		    } else {
		    	// Show the KML error
			    showKMLLogForce();
			    removeMRU(url);
		    }
		    String kept = previous.afterFailureOf(this, url);
		    if (kept != null) onFileOpen(kept, null, null);
	    }
		updateNavigationDrawerItems();
	}

    private void saveDocument(@Nullable Intent saveAs, @Nullable Runnable next) {
        String url = saveAs == null ? NativeLib.getCurrentFilename() : saveAs.getDataString();
        int result = saveAs == null ? NativeLib.onFileSave() : NativeLib.onFileSaveAs(url);
        if (result == NativeLib.FILE_CHANGED) {
            FailedSave.saved(this);
            return;
        }
        if (!finishSave(result, () -> documentSaved(url, saveAs, next), next))
            showAlert(getString(R.string.f48_message_state_save_failed), true);
    }

    private static boolean flashKeptHere;   // the private copy is of the calculator that is open
    private static boolean flashTold;       // once in a session, and again for another Flash ROM file
    private AlertDialog flashMessage;
    private Runnable afterFlash;            // what the user wanted to do when port 2 had to be saved first
    private boolean leaving;                // the app goes to the background: a message now would not be seen

    private android.content.SharedPreferences flashNotes() {
        return getSharedPreferences("flash_rom", MODE_PRIVATE);
    }

    /** The Flash ROM file it belongs to. */
    private String keptFlashFile() {
        return flashNotes().getString("file", settings.getString("settings_flash_port2", ""));
    }

    private java.io.File keptFlash() {
        return new java.io.File(getNoBackupFilesDir(), "flash-not-written.49g");
    }

    /** Android can end the app now. What is only in memory of the flash is kept in a private file for the next start. */
    private void keepFlash() {
        if (!NativeLib.isFlashOnlyInMemory(false)) return;
        java.io.File kept = keptFlash(), part = new java.io.File(kept.getPath() + ".tmp");
        if (!NativeLib.writeFlashCopy(part.getPath()) || !part.renameTo(kept)) {
            part.delete();
            Log.w(TAG, "No copy of the flash memory");      // an earlier one stays
        }
        flashKeptHere = true;
        flashNotes().edit().putBoolean("notWritten", true).putString("file", settings.getString("settings_flash_port2", "")).commit();
    }

    private void forgetKeptFlash() {
        flashKeptHere = false;
        flashNotes().edit().clear().commit();
        keptFlash().delete();
    }

    private void flashOnReturn() {
        // without the note: Android has ended the app while it wrote to the Flash ROM file
        if (!flashNotes().getBoolean("notWritten", false) && !keptFlash().isFile()) return;
        if (!NativeLib.isFlashOnlyInMemory(false)) {
            if (flashKeptHere || isKeptFlashWritten()) forgetKeptFlash();
            else tellFlashKept();
        } else {                        // the calculator still has it; the copy stays until a file has it
            if (!flashTold && NativeLib.isFlashOnlyInMemory(true)) tellFlashNotWritten(null);
        }
    }

    /** The file got it after all, when the calculator was closed. */
    private boolean isKeptFlashWritten() {
        try {
            return DocumentFiles.same(new java.io.FileInputStream(keptFlash()),
                    getContentResolver().openInputStream(Uri.parse(keptFlashFile())));
        } catch (IOException | RuntimeException e) {
            return false;
        }
    }

    /** Before the flash memory is let go: only when all of it is in its file, or the user does without. */
    private void whenFlashSaved(Runnable next) {
        if (NativeLib.isFlashOnlyInMemory(true)) tellFlashNotWritten(next);
        else next.run();
    }

    /** Another faceplate keeps the flash memory. Its file is read again, but not when it does not have everything. */
    private void loadFlashForFace() {
        if (!NativeLib.isFlashOnlyInMemory(false)) updateFromPreferences("settings_flash_port2", true);
    }

    private void tellFlashNotWritten(@Nullable Runnable next) {
        if (flashMessage != null && flashMessage.isShowing()) {
            if (next == null) return;
            flashMessage.dismiss();
        }
        flashTold = true;
        String text = getString(R.string.f48_flash_not_written, getFilenameFromURL(settings.getString("settings_flash_port2", "")));
        AlertDialog.Builder message = new AlertDialog.Builder(this)
                .setTitle(getString(R.string.f48_flash_not_written_title))
                .setMessage(next == null ? text : text + getString(R.string.f48_flash_not_written_next))
                .setPositiveButton(R.string.f48_flash_save, org.emulator.calculator.OpenCalculator.only(this, (dialog, which) -> pickFlashFile(next)))
                .setNegativeButton(android.R.string.cancel, null);
        if (next != null) message.setNeutralButton(R.string.f48_flash_continue, org.emulator.calculator.OpenCalculator.only(this, (dialog, which) -> {
            NativeLib.giveUpFlashChanges();
            forgetKeptFlash();
            next.run();
        }));
        flashMessage = message.show();
    }

    /** The app was ended before the user could save port 2. */
    private void tellFlashKept() {
        if (flashMessage != null && flashMessage.isShowing()) return;
        boolean kept = keptFlash().isFile();
        AlertDialog.Builder message = new AlertDialog.Builder(this)
                .setTitle(getString(R.string.f48_flash_not_written_title))
                .setMessage(getString(kept ? R.string.f48_flash_kept : R.string.f48_flash_lost, getFilenameFromURL(keptFlashFile())))
                .setCancelable(false);
        if (kept) message.setPositiveButton(R.string.f48_flash_save, (dialog, which) -> pickFlashFile(null))
                .setNegativeButton(R.string.f48_flash_discard, (dialog, which) -> forgetKeptFlash());
        else message.setPositiveButton(android.R.string.ok, (dialog, which) -> forgetKeptFlash());
        flashMessage = message.show();
    }

    private void pickFlashFile(@Nullable Runnable next) {
        afterFlash = next;
        Intent intent = new Intent(Intent.ACTION_CREATE_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("*/*");
        intent.putExtra(Intent.EXTRA_TITLE, "FlashROM.49g");
        startActivityForResult(intent, INTENT_SAVE_FLASH_ROM);
    }

    private void saveFlashAs(Uri uri, Intent data, @Nullable Runnable next) {
        boolean live = NativeLib.isFlashOnlyInMemory(false);
        java.io.File source = live ? new java.io.File(getNoBackupFilesDir(), "flash-to-save.tmp") : keptFlash();
        boolean written = false;
        try {
            if (live && !NativeLib.writeFlashCopy(source.getPath())) throw new IOException("No copy of the flash memory");
            DocumentFiles.copyRom(new java.io.FileInputStream(source), () -> getContentResolver().openOutputStream(uri, "wt"));
            written = DocumentFiles.same(new java.io.FileInputStream(source), getContentResolver().openInputStream(uri));
        } catch (IOException | RuntimeException e) {
            Log.w(TAG, "Could not save the flash memory", e);
        }
        if (live) source.delete();
        if (!written) {                     // the calculator, or the private copy, still has it
            showAlert(getString(R.string.f48_flash_save_failed), true);
            return;
        }
        if (!live && !keptFlashFile().equals(settings.getString("settings_flash_port2", null))) {
            forgetKeptFlash();
            new AlertDialog.Builder(this).setMessage(getString(R.string.f48_flash_saved_only)).setPositiveButton(android.R.string.ok, null).show();
            return;
        }
        NativeLib.giveUpFlashChanges();     // for the old file: they are in the new one
        loadFlashROM(uri, data);
        forgetKeptFlash();
        // the state names the Flash ROM file it belongs to
        String name = NativeLib.getCurrentFilename();
        if (name != null && !name.isEmpty()) saveDocument(null, next);
        else {
            FailedSave.keepUnsaved(this);
            if (next != null) next.run();
        }
    }

    // New, Open and Close must leave the current calculator intact if the core couldn't save it.
    interface Saved { boolean run(); }

    static boolean finishSave(int result, Saved saved, @Nullable Runnable next) {
        if (result != 1) return false;
        boolean complete = saved.run();
        if (complete && next != null) next.run();
        return true;
    }

    private boolean documentSaved(String url, @Nullable Intent saveAs, @Nullable Runnable next) {
        FailedSave.saved(this);
        // The flash memory was written with the state. Loading its file again here would take the patch out of the ROM and reset the calculator.
        if (saveAs != null) {
            displayFilename(url);
            Utils.makeUriPersistable(this, saveAs, saveAs.getData());
            saveLastDocument(url);
        }
        if (port2CardFailed()) return false;
        // Like the card: what is only in memory would be lost with this calculator.
        if (NativeLib.isFlashOnlyInMemory(true)) {
            showAlert(getString(R.string.message_state_saved, getFilenameFromURL(url)));
            if (!leaving && (next != null || !flashTold)) tellFlashNotWritten(next);
            return false;
        }
        String flash = settings.getString("settings_flash_port2", null);
        if (flash != null && !flash.isEmpty())
            showAlert(getString(R.string.f48_message_state_and_flash_saved, getFilenameFromURL(url), getFilenameFromURL(flash)));
        else
            showAlert(getString(R.string.message_state_saved, getFilenameFromURL(url)));
        return true;
    }

    /** Says so when the card in Port 2 could not be written together with the calculator. */
    private boolean port2CardFailed() {
        if (!NativeLib.isDocumentAvailable() || !NativeLib.takePort2CardFailure()) return false;
        if (org.emulator.calculator.CardFile.isChanged()) {
            if (!leaving) tellCardChanged(null);        // else on return
            return true;
        }
        showAlert(getString(R.string.f48_message_port2_save_failed,
                getFilenameFromURL(settings.getString("settings_port2load", ""))), true);
        return true;
    }

    private AlertDialog cardMessage;
    private java.io.File cardAside;         // for the picker; null: the card in the calculator

    private void cardOnReturn() {
        if (isFinishing() || isDestroyed()) return;
        java.io.File aside = org.emulator.calculator.CardFile.aside(this);
        if (aside != null) tellCardChanged(aside);
        else if (NativeLib.isDocumentAvailable() && org.emulator.calculator.CardFile.isChanged()) tellCardChanged(null);
    }

    /** Another app has changed the card file: nothing is written over it, and ours goes to a file of its own. */
    private void tellCardChanged(@Nullable java.io.File aside) {
        if (cardMessage != null && cardMessage.isShowing()) return;
        AlertDialog.Builder message = new AlertDialog.Builder(this)
                .setMessage(aside != null ? getString(R.string.f48_card_aside)
                        : getString(R.string.f48_card_changed, getFilenameFromURL(settings.getString("settings_port2load", ""))))
                .setNegativeButton(R.string.message_aside_later, null);
        if (aside == null) message.setPositiveButton(R.string.f48_flash_save, org.emulator.calculator.OpenCalculator.only(this, (dialog, which) -> pickCardFile(null)));
        else message.setPositiveButton(R.string.f48_flash_save, (dialog, which) -> pickCardFile(aside))
                .setNeutralButton(R.string.f48_flash_discard, (dialog, which) -> {
                    if (!aside.delete()) Log.w(TAG, "The card stays");
                });
        cardMessage = message.show();
    }

    private void pickCardFile(@Nullable java.io.File aside) {
        cardAside = aside;
        Intent intent = new Intent(Intent.ACTION_CREATE_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("*/*");
        intent.putExtra(Intent.EXTRA_TITLE, "shared.bin");
        startActivityForResult(intent, INTENT_SAVE_CARD);
    }

    private void saveCardAs(Uri uri, Intent data) {
        java.io.File aside = cardAside;
        cardAside = null;
        boolean changed = org.emulator.calculator.CardFile.isChanged();
        if (aside == null && !changed) aside = org.emulator.calculator.CardFile.aside(this);     // Android had ended the app
        if (aside == null && !changed || !org.emulator.calculator.CardFile.saveAs(this, aside, uri)) {
            showAlert(getString(R.string.f48_card_save_failed), true);
            return;
        }
        if (aside != null) {
            showAlert(getString(R.string.f48_card_saved_only), true);
            return;
        }
        // the calculator goes on with the new file
        Utils.makeUriPersistable(this, data, uri);
        NativeLib.port2CardIsCurrent();
        settings.putString("settings_port2load", uri.toString());
        updateFromPreferences("settings_port2", true);
        String name = NativeLib.getCurrentFilename();
        if (name != null && !name.isEmpty()) saveDocument(null, null);
        else FailedSave.keepUnsaved(this);
    }

    private void displayFilename(String stateFileURL) {
        String displayName = getFilenameFromURL(stateFileURL == null ? "" : stateFileURL);
	    String port2FileURL = settings.getString("settings_flash_port2", null);
        if(port2FileURL != null && !port2FileURL.isEmpty())
	        displayName += " " + getFilenameFromURL(port2FileURL);
        View headerView = displayKMLTitle();
        if(headerView != null) {
            TextView textViewSubtitle = headerView.findViewById(R.id.nav_header_subtitle);
            if (textViewSubtitle != null)
                textViewSubtitle.setText(displayName);
        }
    }

    private String getFilenameFromURL(String url) {
        String displayName = "";
        try {
            displayName = Utils.getFileName(this, url);
        } catch(Exception e) {
            // Do nothing
        }
        return displayName;
    }

    private View displayKMLTitle() {
        View headerView = null;
        NavigationView navigationView = findViewById(R.id.nav_view);
        if (navigationView != null) {
            headerView = navigationView.getHeaderView(0);
            if (headerView != null) {
                TextView textViewTitle = headerView.findViewById(R.id.nav_header_title);
                if (textViewTitle != null)
                    textViewTitle.setText(NativeLib.getKMLTitle());
                changeHeaderIcon();
            }
        }
        return headerView;
    }

    private void changeHeaderIcon() {
        NavigationView navigationView = findViewById(R.id.nav_view);
        View headerView = navigationView.getHeaderView(0);
        if (headerView != null) {
            ImageView imageViewIcon = headerView.findViewById(R.id.nav_header_icon);
            if (imageViewIcon != null) {
                if (bitmapIcon != null)
                    imageViewIcon.setImageBitmap(bitmapIcon);
                else
                    imageViewIcon.setImageDrawable(null);
            }
        }
    }

    private void showKMLLog() {
        if(settings.getBoolean("settings_alwaysdisplog", false)) {
            showKMLLogForce();
        }
    }

    private void showKMLLogForce() {
        String kmlLog = NativeLib.getKMLLog();
        new AlertDialog.Builder(this)
                .setTitle(getString(R.string.message_kml_script_compilation_result))
                .setMessage(kmlLog)
                .setPositiveButton(android.R.string.ok, (dialog, which) -> {
                }).show();
    }

    // Method used from JNI!

	@SuppressWarnings("UnusedDeclaration")
	public int updateCallback(int type, int param1, int param2) {

		mainScreenView.updateCallback(type, param1, param2);
		return -1;
	}

    private final DocumentFiles documents = new DocumentFiles();

    public int openFileFromContentResolver(String fileURL, int writeAccess) {
        return documents.open(writeAccess, mode ->
                getContentResolver().openFileDescriptor(Uri.parse(fileURL), mode));
    }

    @SuppressWarnings("UnusedDeclaration")
    public int openFileInFolderFromContentResolver(String filename, String folderURL, int writeAccess) {
        if (filename == null) return -1;
        if (filename.startsWith("content://")) return openFileFromContentResolver(filename, writeAccess);
        return documents.open(writeAccess, mode -> {
            DocumentFile file = documents.children(this, folderURL).get(filename);
            return file == null ? null : getContentResolver().openFileDescriptor(file.getUri(), mode);
        });
    }

    @SuppressWarnings("UnusedDeclaration")
    public int closeFileFromContentResolver(int fd) {
        return documents.close(fd);
    }

	public void showAlert(String text) {
		showAlert(text, false);
	}

	public void showAlert(String text, boolean lengthLong) {
        Utils.showAlert(this, text, lengthLong);
    }

    @SuppressWarnings("UnusedDeclaration")
    public void sendMenuItemCommand(int menuItem) {
        switch (menuItem) {
            case 1: // FILE_NEW
                OnFileNew();
                break;
            case 2: // FILE_OPEN
                OnFileOpen();
                break;
            case 3: // FILE_SAVE
                OnFileSave();
                break;
            case 4: // FILE_SAVEAS
                OnFileSaveAs();
                break;
            case 5: // FILE_EXIT
                break;
            case 6: // EDIT_COPY_SCREEN
                OnViewCopy();
                break;
            case 7: // FILE_SETTINGS
                OnSettings();
                break;
            case 8: // EDIT_RESET
                OnViewReset();
                break;
            case 9: // EDIT_LOAD_OBJECT
                OnObjectLoad();
                break;
            case 10: // EDIT_SAVE_OBJECT
                OnObjectSave();
                break;
            case 11: // HELP_ABOUT
                OnAbout();
                break;
            case 12: // HELP_TOPICS
                OnTopics();
                break;
            case 13: // FILE_CLOSE
                OnFileClose();
                break;
            case 14: // EDIT_BACKUP_SAVE
                OnBackupSave();
                break;
            case 15: // EDIT_BACKUP_RESTORE
                OnBackupRestore();
                break;
            case 16: // EDIT_BACKUP_DELETE
                OnBackupDelete();
                break;
            case 17: // VIEW_SCRIPT
                OnViewScript();
                break;
            case 18: // EDIT_PORT_CONFIGURATION
                break;
            case 19: // EDIT_COPY_STRING
                OnStackCopy();
                break;
            case 20: // EDIT_PASTE_STRING
                OnStackPaste();
                break;
            case 21: // TOOL_DISASM
                break;
            case 22: // TOOL_DEBUG
                break;
            case 23: // TOOL_MACRO_RECORD
                break;
            case 24: // TOOL_MACRO_PLAY
                break;
            case 25: // TOOL_MACRO_STOP
                OnMacroStop();
                break;
            case 26: // TOOL_MACRO_SETTINGS
                break;
	        case 201: // Custom: CUSTOM_PIXEL_BORDER_ON
		        settings.putBoolean("settings_lcd_pixel_borders", true);
		        updateFromPreferences("settings_lcd_pixel_borders", true);
		        break;
	        case 202: // Custom: CUSTOM_PIXEL_BORDER_OFF
		        settings.putBoolean("settings_lcd_pixel_borders", false);
		        updateFromPreferences("settings_lcd_pixel_borders", true);
		        break;
	        case 203: // Custom: CUSTOM_PIXEL_BORDER_TOGGLE
		        boolean usePixelBorders = settings.showLcdPixelBorders();
				settings.putBoolean("settings_lcd_pixel_borders", !usePixelBorders);
		        updateFromPreferences("settings_lcd_pixel_borders", true);
		        break;
            default:
                break;
        }
    }

    @SuppressWarnings("UnusedDeclaration")
    public int getFirstKMLFilenameForType(char chipsetType) {
        if (skinRecovery == null) return 0;
        String savedName = NativeLib.getCurrentKml();
        extractKMLScripts();
        KMLScriptItem item = skinRecovery.next(kmlScripts, chipsetType, savedName);
        if (item == null && !kmlFolderUseDefault) {
            kmlFolderUseDefault = true;
            kmlFolderChange = true;
            extractKMLScripts();
            item = skinRecovery.next(kmlScripts, chipsetType, savedName);
        }
        if (item == null) {
            showAlert(getString(R.string.message_open_kml_not_found_alert), true);
            return 0;
        }
        if (!prepareSkin(item)) return 0;
        int message = kmlFolderUseDefault ? R.string.message_open_kml_not_found_alert_trying_other2
                : R.string.message_open_kml_not_found_alert_trying_other1;
        showAlert(getString(message, item.filename), true);
        NativeLib.setCurrentKml(item.filename);
        NativeLib.setEmuDirectory(item.folder);
        return 1;
    }

    @SuppressWarnings("UnusedDeclaration")
    public void clipboardCopyText(String text) {
        // Gets a handle to the clipboard service.
        ClipboardManager clipboard = (ClipboardManager)getSystemService(Context.CLIPBOARD_SERVICE);
        if(clipboard != null) {
            ClipData clip = ClipData.newPlainText("simple text", text);
            // Set the clipboard's primary clip.
            clipboard.setPrimaryClip(clip);
        }
    }
    @SuppressWarnings("UnusedDeclaration")
    public String clipboardPasteText() {
        ClipboardManager clipboard = (ClipboardManager)getSystemService(Context.CLIPBOARD_SERVICE);
        if (clipboard != null && clipboard.hasPrimaryClip()) {
            ClipData clipData = clipboard.getPrimaryClip();
            if(clipData != null) {
                ClipData.Item item = clipData.getItemAt(0);
                // Gets the clipboard as text.
                CharSequence pasteData = item.getText();
                if (pasteData != null)
                    return pasteData.toString();
            }
        }
        return "";
    }

    @SuppressWarnings("UnusedDeclaration")
    public void performHapticFeedback() {
	    Utils.vibrate(vibrator, settings.getInt("settings_haptic_feedback_duration", org.emulator.calculator.HapticFeedback.DEFAULT_MS));
    }

	@SuppressWarnings("UnusedDeclaration")
    public void sendByteUdp(int byteSent) {
        printerSimulator.write(byteSent);
    }

    @SuppressWarnings("UnusedDeclaration")
    public synchronized void setKMLIcon(int imageWidth, int imageHeight, byte[] pixels) {
        if(imageWidth > 0 && imageHeight > 0 && pixels != null) {
            try {
                bitmapIcon = Bitmap.createBitmap(imageWidth, imageHeight, Bitmap.Config.ARGB_8888);
                ByteBuffer buffer = ByteBuffer.wrap(pixels);
                bitmapIcon.copyPixelsFromBuffer(buffer);
            } catch (Exception ex) {
                // Cannot load the icon
                bitmapIcon = null;
            }
        } else if(bitmapIcon != null) {
            bitmapIcon = null;
        }
        if(bitmapIcon == null)
            // Try to load the app icon
            bitmapIcon = getApplicationIconBitmap();
        changeHeaderIcon();
    }

	private int serialIndex = 1;
	private final HashMap<Integer, Serial> serialsById = new HashMap<>();

	@SuppressWarnings("UnusedDeclaration")
	int openSerialPort(String serialPort) {
		// Search if this same serial port is not already opened


		int serialPortId = serialIndex;
		Serial serial = new Serial(this, serialPortId);
		if(serial.connect(serialPort)) {
			serialsById.put(serialPortId, serial);
			serialIndex++;
			runOnUiThread(() -> {
				int resId = Utils.resId(MainActivity.this, "string", "serial_connection_succeeded");
				Toast.makeText(MainActivity.this, resId, Toast.LENGTH_SHORT).show();
			});
			return serialPortId;
		} else {
			runOnUiThread(() -> {
				String connectionStatus = serial.getConnectionStatus();
				try {
					int resId = Utils.resId(MainActivity.this, "string", connectionStatus);
					Toast.makeText(MainActivity.this, resId, Toast.LENGTH_SHORT).show();
				} catch (Exception ex) {
					Log.e(TAG, "Unknown error, connectionStatus: " + connectionStatus + ", " + ex.getMessage());
					Toast.makeText(MainActivity.this, "Unknown error, connectionStatus: " + connectionStatus, Toast.LENGTH_SHORT).show();
				}
			});
			return 0;
		}
	}

	@SuppressWarnings("UnusedDeclaration")
	int closeSerialPort(int serialPortId) {
		Integer serialPortIdInt = serialPortId;
		Serial serial = serialsById.get(serialPortIdInt);
		if(serial != null) {
			serialsById.remove(serialPortIdInt);
			serial.disconnect();
			runOnUiThread(() -> {
				int resId = Utils.resId(MainActivity.this, "string", "serial_disconnection_succeeded");
				Toast.makeText(MainActivity.this, resId, Toast.LENGTH_SHORT).show();
			});
			return 1;
		}
		return 0;
	}

	@SuppressWarnings("UnusedDeclaration")
	int setSerialPortParameters(int serialPortId, int baudRate) {
		Integer serialPortIdInt = serialPortId;
		Serial serial = serialsById.get(serialPortIdInt);
		if(serial != null && serial.setParameters(baudRate))
			return 1;
		return 0;
	}

	@SuppressWarnings("UnusedDeclaration")
	byte[] readSerialPort(int serialPortId, int nNumberOfBytesToRead) {
		Integer serialPortIdInt = serialPortId;
		Serial serial = serialsById.get(serialPortIdInt);
		if(serial != null)
			return serial.read(nNumberOfBytesToRead);
		return new byte[0];
	}

	@SuppressWarnings("UnusedDeclaration")
	int writeSerialPort(int serialPortId, byte[] buffer) {
		Integer serialPortIdInt = serialPortId;
		Serial serial = serialsById.get(serialPortIdInt);
		if(serial != null)
			return serial.write(buffer);
		return 0;
	}

	@SuppressWarnings("UnusedDeclaration")
	int serialPortPurgeComm(int serialPortId, int dwFlags) {
		Integer serialPortIdInt = serialPortId;
		Serial serial = serialsById.get(serialPortIdInt);
		if(serial != null)
			return serial.purgeComm(dwFlags);
		return 0;
	}

	@SuppressWarnings("UnusedDeclaration")
	int serialPortSetBreak(int serialPortId) {
		Integer serialPortIdInt = serialPortId;
		Serial serial = serialsById.get(serialPortIdInt);
		if(serial != null)
			return serial.setBreak();
		return 0;
	}

	@SuppressWarnings("UnusedDeclaration")
	int serialPortClearBreak(int serialPortId) {
		Integer serialPortIdInt = serialPortId;
		Serial serial = serialsById.get(serialPortIdInt);
		if(serial != null)
			return serial.clearBreak();
		return 0;
	}


	private Bitmap getApplicationIconBitmap() {
        Drawable drawable = getApplicationInfo().loadIcon(getPackageManager());
        if (drawable instanceof BitmapDrawable) {
            BitmapDrawable bitmapDrawable = (BitmapDrawable) drawable;
            if (bitmapDrawable.getBitmap() != null)
                return bitmapDrawable.getBitmap();
        }

        if (drawable.getIntrinsicWidth() <= 0 || drawable.getIntrinsicHeight() <= 0)
            return Bitmap.createBitmap(1, 1, Bitmap.Config.ARGB_8888); // Single color bitmap will be created of 1x1 pixel
        else
            return Bitmap.createBitmap(drawable.getIntrinsicWidth(), drawable.getIntrinsicHeight(), Bitmap.Config.ARGB_8888);
    }

    private void setPort1Settings(boolean port1Plugged, boolean port1Writable) {
	    Package pack = this.getClass().getPackage();
    	if(pack != null && pack.getName().equals("org.emulator.forty.eight")) {
		    settings.putBoolean("settings_port1en", port1Plugged);
		    settings.putBoolean("settings_port1wr", port1Writable);
		    updateFromPreferences("settings_port1", true);
	    }
    }

    private void updateFromPreferences(String key, boolean isDynamic) {
        int isDynamicValue = isDynamic ? 1 : 0;
        if(key == null) {
            String[] settingKeys = {
                    "settings_realspeed", "settings_grayscale", "settings_rotation", "settings_fill_screen", "settings_expand_keys", "settings_allow_pinch_zoom", "settings_lcd_overlapping_mode", "settings_lcd_pixel_borders",
                    "settings_hide_bar", "settings_hide_button_menu", "settings_sound_volume", "settings_haptic_feedback",
                    "settings_background_kml_color", "settings_background_fallback_color",
					"settings_printer_model", "settings_macro", "settings_side_panel", "settings_side_panel_left",
                    "settings_kml", "settings_port1", "settings_port2",
                    "settings_flash_port2",
                    "settings_serial_ports_wire", "settings_serial_ports_ir", "settings_serial_slowdown" };
			for (String settingKey : settingKeys)
                updateFromPreferences(settingKey, false);
        } else {
            switch (key) {
                case "settings_realspeed":
	            case "settings_grayscale":
	            case "settings_serial_slowdown":
		            NativeLib.setConfiguration(key, isDynamicValue, settings.getBoolean(key, false) ? 1 : 0, 0, null);
                    break;

                case "settings_rotation":
                    int rotationMode = 0;
                    try {
						rotationMode = Integer.parseInt(settings.getString("settings_rotation", "0"));
                    } catch (NumberFormatException ex) {
                        // Catch bad number format
                    }
                    mainScreenView.setRotationMode(rotationMode, isDynamic);
                    break;
                case "settings_auto_layout":
                case "settings_fill_screen":
                case "settings_stretch_lcd":
                    // A legacy explicit stretch maps to both options. Fit, Auto Zoom,
                    // and Auto Rotation migrate to proportional fit.
                    boolean legacyFill = "3".equals(settings.getString("settings_auto_layout", ""));
                    boolean fill = settings.getBoolean("settings_fill_screen", legacyFill);
                    mainScreenView.setFaceLayout(fill, settings.getBoolean("settings_stretch_lcd", legacyFill), isDynamic);
                    break;
                case "settings_expand_keys":
                    NativeLib.setExpandedKeyTargets(settings.getBoolean(key, true));
                    break;
                case "settings_allow_pinch_zoom":
					mainScreenView.setAllowPinchZoom(settings.getBoolean("settings_allow_pinch_zoom", true));
                    break;
                case "settings_lcd_overlapping_mode":
                    int overlappingLCDMode = LCDOverlappingView.OVERLAPPING_LCD_MODE_NONE;
                    try {
						overlappingLCDMode = Integer.parseInt(settings.getString("settings_lcd_overlapping_mode", "0"));
                    } catch (NumberFormatException ex) {
                        // Catch bad number format
                    }
                    lcdOverlappingView.setOverlappingLCDMode(overlappingLCDMode);
                    break;
	            case "settings_lcd_pixel_borders":
					boolean usePixelBorders = settings.showLcdPixelBorders();
		            mainScreenView.setUsePixelBorders(usePixelBorders);
		            lcdOverlappingView.setUsePixelBorders(usePixelBorders);
		            break;
                case "settings_hide_bar":
                case "settings_hide_bar_status":
                case "settings_hide_bar_nav":
	                updateSystemUI();
                    break;
                case "settings_hide_button_menu":
					imageButtonMenu.setVisibility(settings.getBoolean("settings_hide_button_menu", false) ? View.GONE : View.VISIBLE);
                    break;

                case "settings_sound_volume": {
					int volumeOption = settings.getInt("settings_sound_volume", 64);
                    NativeLib.setConfiguration("settings_sound_volume", isDynamicValue, volumeOption, 0, null);
                    break;
                }
                case "settings_haptic_feedback":
	            case "settings_haptic_feedback_duration":
                    // Nothing to do
                    break;

                case "settings_background_kml_color":
					mainScreenView.setBackgroundKmlColor(settings.getBoolean("settings_background_kml_color", false));
                    break;
                case "settings_background_fallback_color":
                    try {
						mainScreenView.setBackgroundFallbackColor(Integer.parseInt(settings.getString("settings_background_fallback_color", "0")));
                    } catch (NumberFormatException ex) {
                        // Catch bad number format
                    }
                    break;
                case "settings_side_panel":
                    sidePanel.setEnabled(settings.getBoolean("settings_side_panel", false));
                    break;
                case "settings_side_panel_left":
                    sidePanel.setLeft(settings.getBoolean("settings_side_panel_left", false));
                    break;
                case "settings_printer_model":
                    try {
						printerSimulator.setPrinterModel82240A(Integer.parseInt(settings.getString("settings_printer_model", "1")) == 0);
                    } catch (NumberFormatException ex) {
                        // Catch bad number format
                    }
                    break;

                case "settings_kml":
                case "settings_kml_default":
                case "settings_kml_folder":
					loadKMLFolder();
                    break;

                case "settings_macro":
                case "settings_macro_real_speed":
                case "settings_macro_manual_speed":
					boolean macroRealSpeed = settings.getBoolean("settings_macro_real_speed", true);
					int macroManualSpeed = settings.getInt("settings_macro_manual_speed", 500);
                    NativeLib.setConfiguration("settings_macro", isDynamicValue, macroRealSpeed ? 1 : 0, macroManualSpeed, null);
                    break;

                case "settings_port1":
                case "settings_port1en":
                case "settings_port1wr":
                    NativeLib.setConfiguration("settings_port1", isDynamicValue,
							settings.getBoolean("settings_port1en", false) ? 1 : 0,
							settings.getBoolean("settings_port1wr", false) ? 1 : 0,
                            null);
                    break;
                case "settings_port2":
                case "settings_port2en":
                case "settings_port2wr":
                case "settings_port2load":
                    NativeLib.setConfiguration("settings_port2", isDynamicValue,
							settings.getBoolean("settings_port2en", false) ? 1 : 0,
							settings.getBoolean("settings_port2wr", false) ? 1 : 0,
							settings.getString("settings_port2load", ""));
                    String previousCard = NativeLib.takePort2ChangeFailure();
                    if (previousCard != null) {
                        settings.putBoolean("settings_port2en", NativeLib.getPort2Plugged());
                        settings.putBoolean("settings_port2wr", NativeLib.getPort2Writable());
                        settings.putString("settings_port2load", previousCard);
                        showAlert(getString(R.string.f48_message_port2_change_failed), true);
                    }
                    break;
	            case "settings_flash_port2":
		            String settingsFlashPort2Url = settings.getString("settings_flash_port2", null);
	            	if(settingsFlashPort2Url != null)
			            loadFlashROM(Uri.parse(settingsFlashPort2Url), null);
		            break;
	            case "settings_serial_ports_wire":
		            NativeLib.setConfiguration("settings_serial_ports_wire", isDynamicValue, 0, 0,
				            DevicesFragment.SerialConnectParameters.fromSettingsString(settings.getString("settings_serial_ports_wire", "")).toWin32String());
	            	break;
	            case "settings_serial_ports_ir":
		            NativeLib.setConfiguration("settings_serial_ports_ir", isDynamicValue, 0, 0,
				            DevicesFragment.SerialConnectParameters.fromSettingsString(settings.getString("settings_serial_ports_ir", "")).toWin32String());
		            break;
            }
        }
    }

	@Override
	public void onWindowFocusChanged(boolean hasFocus) {
		super.onWindowFocusChanged(hasFocus);
		if (hasFocus) {
			updateSystemUI();
		}
	}

	private void updateSystemUI() {
		boolean hideBarStatus = settings.getBoolean("settings_hide_bar_status", false);
		boolean hideBarNav = settings.getBoolean("settings_hide_bar_nav", false);
		WindowInsetsControllerCompat windowInsetsController = WindowCompat.getInsetsController(getWindow(), getWindow().getDecorView());
		boolean isNightMode = (getResources().getConfiguration().uiMode & Configuration.UI_MODE_NIGHT_MASK) == Configuration.UI_MODE_NIGHT_YES;
		windowInsetsController.setAppearanceLightStatusBars(!isNightMode);
		windowInsetsController.setAppearanceLightNavigationBars(!isNightMode);

        windowInsetsController.setSystemBarsBehavior(
                WindowInsetsControllerCompat.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
        if (hideBarStatus) windowInsetsController.hide(WindowInsetsCompat.Type.statusBars());
        else windowInsetsController.show(WindowInsetsCompat.Type.statusBars());
        if (hideBarNav) windowInsetsController.hide(WindowInsetsCompat.Type.navigationBars());
        else windowInsetsController.show(WindowInsetsCompat.Type.navigationBars());
	}
}
