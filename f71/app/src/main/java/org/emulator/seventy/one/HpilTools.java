package org.emulator.seventy.one;

import android.app.Activity;
import androidx.appcompat.app.AlertDialog;
import android.content.ClipData;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.provider.OpenableColumns;
import android.text.InputType;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.TextView;

import org.emulator.calculator.LargeScreen;
import org.emulator.calculator.LoadGuard;
import org.emulator.calculator.NativeLib;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.CountDownLatch;

/**
 * Load Program, the HP-IL drives and DOSLINK of the Edit group. The picker is the
 * Storage Access Framework; what it hands over is copied into the files of the app, because the
 * emulator core works on files. Images stay there while they are mounted; "Export" gives a copy
 * back to the place the user chooses.
 */
final class HpilTools {
    static final int REQUEST_LOAD_PROGRAM = 21;
    // The result request survives activity recreation. Each drive action reserves two
    // consecutive codes, so restoring a picker needs no pending fields on the activity.
    static final int REQUEST_MOUNT_DRIVE = 22;       // 22, 23
    static final int REQUEST_EXPORT_DRIVE = 24;      // 24, 25
    static final int REQUEST_DOSLINK_INPUT = 26;
    static final int REQUEST_DOSLINK_SAVE = 27;
    static final int REQUEST_FONT = 28;
    static final int REQUEST_MOUNT_READ_ONLY = 29;   // 29, 30

    private final MainActivity activity;
    private volatile AlertDialog progress;
    private volatile TextView progressText;
    private volatile Runnable atReport;

    HpilTools(MainActivity activity) {
        this.activity = activity;
    }

    // ---- helpers
    private File dir(String name) {
        File d = new File(activity.getFilesDir(), name);
        //noinspection ResultOfMethodCallIgnored
        d.mkdirs();
        return d;
    }

    static String displayName(Activity activity, Uri uri) {
        String name = null;
        try (Cursor c = activity.getContentResolver().query(uri, new String[]{OpenableColumns.DISPLAY_NAME}, null, null, null)) {
            if (c != null && c.moveToFirst()) name = c.getString(0);
        } catch (RuntimeException ignored) {
            // the provider has no name: the last segment does
        }
        if (name == null || name.isEmpty()) name = uri.getLastPathSegment();
        if (name == null || name.isEmpty()) name = "file";
        return name.replaceAll("[\\\\/:*?\"<>|]", "_");
    }

    private File copyIn(Uri uri, File folder, String name) throws IOException {
        File target = new File(folder, name);
        try (InputStream in = activity.getContentResolver().openInputStream(uri);
             OutputStream out = new FileOutputStream(target)) {
            if (in == null) throw new IOException("no stream");
            HpilFiles.copy(in, out);
        }
        return target;
    }

    private void copyOut(File source, Uri uri) throws IOException {
        try (InputStream in = new FileInputStream(source);
             OutputStream out = activity.getContentResolver().openOutputStream(uri, "wt")) {
            if (out == null) throw new IOException("no stream");
            HpilFiles.copy(in, out);
        }
    }

    private Intent openIntent(boolean multiple) {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("*/*");
        intent.putExtra(Intent.EXTRA_ALLOW_MULTIPLE, multiple);
        return intent;
    }

    private void pick(Intent intent, int request) {
        activity.launchPicker(intent, request);
    }

    void chooseFont() {
        pick(openIntent(false), REQUEST_FONT);
    }

    // ---- Load Program
    void loadProgram() {
        // The Windows dialog names its file type "HP-71B Files (*.dat;...)". The system picker cannot
        // filter by extension (a content provider may give any type to a file), so it shows every file
        // and the name of the type goes in the title; a file the HP-71B cannot use is reported by the loader
        Intent intent = openIntent(true);
        String filter = activity.getString(R.string.load_program_filter);
        intent.putExtra(Intent.EXTRA_TITLE, filter);
        android.widget.Toast.makeText(activity, filter, android.widget.Toast.LENGTH_LONG).show();
        pick(intent, REQUEST_LOAD_PROGRAM);
    }

    private File stage(Uri uri, String folder, String prefix) throws IOException {
        return HpilFiles.stage(dir(folder), prefix + displayName(activity, uri),
                activity.getContentResolver().openInputStream(uri));
    }

    private String[] drivePaths() {
        return new String[]{LargeScreen.driveStatus(1)[2], LargeScreen.driveStatus(2)[2]};
    }

    private void saveDrives(String... previous) {
        LargeScreen.save(activity);
        String[] mounted = drivePaths();
        // Only the loader's read-only copies are temporary. Writable images stay in hpil.
        for (String path : previous)
            if (!path.isEmpty()) HpilFiles.discard(dir("loadprog"), new File(path), mounted);
    }

    private void runLoad(List<Uri> uris) {
        List<String> names = new ArrayList<>();
        for (Uri uri : uris) names.add(displayName(activity, uri));
        LoadGuard.start(activity, false, true, android.text.TextUtils.join(", ", names), () -> load(uris));
    }

    private void load(List<Uri> uris) {
        String[] previous = drivePaths();
        List<String> staged = new ArrayList<>();
        // a disk that was loaded: at the report, before the calculator is saved, for the app can end before its OK
        final boolean[] done = {false};
        Runnable noteDrives = () -> {
            String[] mounted = drivePaths();
            if (done[0] || !staged.contains(mounted[0]) && !staged.contains(mounted[1])) return;
            done[0] = true;
            LargeScreen.loopChanged();
            saveDrives(previous);
        };
        atReport = noteDrives;
        try {
            for (Uri uri : uris) staged.add(stage(uri, "loadprog", "").getAbsolutePath());
            if (!activity.isDestroyed() && !activity.isFinishing())
                LargeScreen.loadProgram(staged.toArray(new String[0]));
        } catch (IOException | SecurityException e) {
            activity.runOnUiThread(() -> activity.showAlert(activity.getString(R.string.message_file_not_read)));
        } finally {
            Thread thread = Thread.currentThread();
            activity.runOnUiThread(() -> {
                if (activity.isDestroyed()) return;
                hideProgress();
                noteDrives.run();
                String[] mounted = drivePaths();
                // Never sweep another load's files, even if it chose the same display name.
                for (String path : staged)
                    HpilFiles.discard(dir("loadprog"), new File(path), mounted);
                activity.refreshAfterNativeChange();
                showDriveNews();
                LoadGuard.ended(activity, thread);
            });
        }
    }

    /** Called by the native loader, on its thread: a question that waits for the answer. */
    boolean askQuestion(String title, String text) {
        final boolean[] answer = {false};
        final CountDownLatch latch = new CountDownLatch(1);
        activity.runOnUiThread(() -> {
            if (activity.isDestroyed()) return;
            new AlertDialog.Builder(activity)
                    .setTitle(title).setMessage(text).setCancelable(false)
                    .setPositiveButton(R.string.yes, (d, w) -> { answer[0] = true; latch.countDown(); })
                    .setNegativeButton(R.string.no, (d, w) -> latch.countDown())
                    .show();
        });
        return LoadGuard.await(latch) && answer[0];
    }

    /** Called by the native loader, on its thread: the report, which waits for its OK. */
    void showMessage(String title, String text) {
        final CountDownLatch latch = new CountDownLatch(1);
        final boolean report = LoadGuard.isWorker();    // other threads of the core have messages too
        activity.runOnUiThread(() -> {
            if (report) {
                if (atReport != null && !activity.isDestroyed()) atReport.run();
                LoadGuard.finished(activity, LoadGuard.isPaste() || "Warning".equals(title) ? text : null);  // the caption of its icon, win32-layer.c
            }
            if (activity.isDestroyed()) return;
            new AlertDialog.Builder(activity)
                    .setTitle(title).setMessage(text).setCancelable(false)
                    .setPositiveButton(android.R.string.ok, (d, w) -> {
                        if (report) LoadGuard.told(activity);
                        latch.countDown();
                    })
                    .show();
        });
        LoadGuard.await(latch);
    }

    void showProgress(String text) {
        activity.runOnUiThread(() -> {
            if (progress == null) {
                TextView view = new TextView(activity);
                view.setPadding(64, 32, 64, 16);
                progressText = view;
                progress = new AlertDialog.Builder(activity)
                        .setTitle(R.string.load_program_title).setView(view).setCancelable(false)
                        .setNegativeButton(android.R.string.cancel, null)
                        .create();
                progress.show();
                // Keep the dialog in front until the loader finishes the current line.
                progress.getButton(AlertDialog.BUTTON_NEGATIVE).setOnClickListener(v -> {
                    v.setEnabled(false);
                    progressText.setText(R.string.load_program_stopping);
                    LargeScreen.cancelLoad();
                });
            }
            if (progress.getButton(AlertDialog.BUTTON_NEGATIVE).isEnabled()) progressText.setText(text);
        });
    }

    void titleProgress(String title) {
        activity.runOnUiThread(() -> {
            if (progress != null) progress.setTitle(title);
        });
    }

    /** Edit, Paste: several lines are typed one by one, and are lost as little as a program when the app ends. */
    void paste(String clipboard) {
        atReport = null;
        int lines = 0;
        for (String line : clipboard.split("[\r\n]")) if (!line.trim().isEmpty()) lines++;
        LoadGuard.start(activity, true, lines > 1, "", () -> {
            Thread thread = Thread.currentThread();
            try {
                LargeScreen.paste(clipboard);
            } finally {
                activity.runOnUiThread(() -> {
                    if (activity.isDestroyed()) return;
                    hideProgress();
                    LoadGuard.ended(activity, thread);
                });
            }
        });
    }

    void hideProgress() {
        AlertDialog dialog = progress;
        progress = null;
        if (dialog != null) dialog.dismiss();
    }

    // ---- the HP-IL drives
    // What is still to be told of drive 1 and 2, until the user has closed the message: an activity made anew shows it again
    private static final String[] news = new String[2];
    private AlertDialog newsDialog;

    /**
     * A disk image that was repaired or refused while a calculator was opened: the core keeps the
     * text until the calculator is on the screen. Of a disk that is refused at every start the user is told once.
     */
    void showDriveNews() {
        if (activity.isFinishing() || activity.isDestroyed() || !NativeLib.isDocumentAvailable()) return;
        if (newsDialog != null && newsDialog.isShowing()) return;
        for (int drive = 1; drive <= 2; drive++) {
            final boolean attached = "1".equals(LargeScreen.driveStatus(drive)[0]);
            if (attached) LargeScreen.setRefusal(activity, drive, null);
            String text = LargeScreen.driveNews(drive);
            if (text != null) news[drive - 1] = text.equals(LargeScreen.getRefusal(activity, drive)) ? null : text;
            if (news[drive - 1] == null) continue;
            final int shown = drive;
            newsDialog = new AlertDialog.Builder(activity).setTitle(R.string.hpil_drives_title).setMessage(news[drive - 1])
                    .setPositiveButton(android.R.string.ok, (d, which) -> newsRead(shown))
                    .setOnCancelListener(d -> newsRead(shown)).create();
            newsDialog.setOnShowListener(d -> {
                if (!attached) LargeScreen.setRefusal(activity, shown, news[shown - 1]);
            });
            newsDialog.show();
            return;
        }
    }

    private void newsRead(int drive) {
        news[drive - 1] = null;
        newsDialog = null;
        showDriveNews();
    }

    void drivesDialog() {
        String[] items = new String[2];
        for (int drive = 1; drive <= 2; drive++) items[drive - 1] = driveLine(drive);
        new AlertDialog.Builder(activity).setTitle(R.string.hpil_drives_title)
                .setItems(items, (d, which) -> driveDialog(which + 1))
                .setNegativeButton(android.R.string.ok, null).show();
        showDriveNews();
    }

    private String driveLine(int drive) {
        String[] s = LargeScreen.driveStatus(drive);
        String name = "HDRIVE" + drive;
        if (!"1".equals(s[0])) return name + ": " + activity.getString(R.string.hpil_no_image);
        File f = new File(s[2]);
        StringBuilder line = new StringBuilder(name).append(": ").append(f.getName());
        if ("1".equals(s[1])) line.append(" (").append(activity.getString(R.string.hpil_read_only)).append(")");
        if (!s[4].isEmpty()) line.append("\n").append(s[4]);
        return line.toString();
    }

    private void driveDialog(final int drive) {
        final String[] s = LargeScreen.driveStatus(drive);
        final boolean attached = "1".equals(s[0]);
        List<String> labels = new ArrayList<>();
        labels.add(activity.getString(R.string.hpil_mount));
        labels.add(activity.getString(R.string.hpil_mount_read_only));
        labels.add(activity.getString(R.string.hpil_create));
        if (attached) {
            labels.add(activity.getString(R.string.hpil_export));
            labels.add(activity.getString(R.string.hpil_eject));
        }
        // an image that was ejected or replaced stays inside the app: the way back to it
        final List<File> kept = HpilFiles.kept(dir("hpil"), drivePaths());
        final int keptItem = kept.isEmpty() ? -1 : labels.size();
        if (keptItem >= 0) labels.add(activity.getString(R.string.hpil_kept));
        new AlertDialog.Builder(activity).setTitle("HDRIVE" + drive)
                .setItems(labels.toArray(new String[0]), (d, which) -> {
                    if (which == keptItem) { keptDialog(drive, kept); return; }
                    switch (which) {
                        case 0: pick(openIntent(false), REQUEST_MOUNT_DRIVE + drive - 1); break;
                        case 1: pick(openIntent(false), REQUEST_MOUNT_READ_ONLY + drive - 1); break;
                        case 2: createDialog(drive, s); break;
                        case 3: exportDrive(drive); break;
                        default: LargeScreen.detachDrive(drive); saveDrives(s[2]); drivesDialog(); break;
                    }
                }).setNegativeButton(android.R.string.cancel, null).show();
    }

    private void keptDialog(final int drive, List<File> kept) {
        java.text.DateFormat date = java.text.DateFormat.getDateTimeInstance(java.text.DateFormat.SHORT, java.text.DateFormat.SHORT);
        String[] items = new String[kept.size()];
        for (int i = 0; i < items.length; i++)
            items[i] = kept.get(i).getName() + "\n" + date.format(new java.util.Date(kept.get(i).lastModified()));
        new AlertDialog.Builder(activity).setTitle("HDRIVE" + drive)
                .setItems(items, (d, which) -> {
                    String[] previous = drivePaths();
                    String error = LargeScreen.mountDrive(drive, kept.get(which).getAbsolutePath(), false);
                    if (error != null) activity.showAlert(error, true);
                    else saveDrives(previous);
                    drivesDialog();
                }).setNegativeButton(android.R.string.cancel, null).show();
    }

    private void createDialog(final int drive, String[] status) {
        final int sectors = status.length > 3 && !status[3].isEmpty() ? Integer.parseInt(status[3]) : 0;
        final EditText label = new EditText(activity);
        label.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_CAP_CHARACTERS);
        label.setText("HDRIVE" + drive);
        LinearLayout box = new LinearLayout(activity);
        box.setPadding(64, 16, 64, 0);
        box.addView(label, new LinearLayout.LayoutParams(-1, -2));
        new AlertDialog.Builder(activity).setTitle(R.string.hpil_create).setView(box)
                .setPositiveButton(android.R.string.ok, (d, w) -> {
                    File image = new File(dir("hpil"), "hdrive" + drive + "-" + System.currentTimeMillis() + ".dat");
                    String error = LargeScreen.createDrive(drive, image.getAbsolutePath(), sectors,
                            label.getText().toString().trim().toUpperCase(java.util.Locale.US));
                    if (error != null) activity.showAlert(error, true);
                    saveDrives(status[2]);
                    drivesDialog();
                }).setNegativeButton(android.R.string.cancel, null).show();
    }

    private void exportDrive(int drive) {
        String[] s = LargeScreen.driveStatus(drive);
        if (!"1".equals(s[0])) return;
        Intent intent = new Intent(Intent.ACTION_CREATE_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("application/octet-stream");
        intent.putExtra(Intent.EXTRA_TITLE, "HDRIVE" + drive + ".dat");
        pick(intent, REQUEST_EXPORT_DRIVE + drive - 1);
    }

    // ---- DOSLINK
    void doslinkDialog() {
        String[] s = LargeScreen.doslinkStatus();
        boolean on = !s[0].isEmpty() || !s[1].isEmpty();
        long bytes = s[1].isEmpty() ? 0 : new File(s[1]).length();
        String[] items = {
                activity.getString(R.string.doslink_input) + ": "
                        + (s[0].isEmpty() ? activity.getString(R.string.doslink_none) : new File(s[0]).getName()),
                activity.getString(R.string.doslink_output) + ": "
                        + (s[1].isEmpty() ? activity.getString(R.string.doslink_none)
                        : bytes + " " + activity.getString(R.string.doslink_bytes)),
                activity.getString(R.string.doslink_receive_only),
                activity.getString(R.string.doslink_clear_pointer),
                activity.getString(R.string.doslink_clear)
        };
        new AlertDialog.Builder(activity).setTitle(on ? activity.getString(R.string.doslink_title)
                        : activity.getString(R.string.doslink_title) + " (" + activity.getString(R.string.doslink_off) + ")")
                .setItems(items, (d, which) -> {
                    switch (which) {
                        case 0: pick(openIntent(false), REQUEST_DOSLINK_INPUT); break;
                        case 1: saveDoslinkOutput(); break;
                        case 2:
                            LargeScreen.doslinkSet("", s[1].isEmpty()
                                    ? new File(dir("doslink"), "output.dat").getAbsolutePath() : s[1]);
                            LargeScreen.save(activity);
                            activity.showAlert(activity.getString(R.string.doslink_ready));
                            break;
                        case 3:
                            // ILPer's "C": read the input again from its start; the next write starts the output over
                            LargeScreen.doslinkClearPointer();
                            activity.showAlert(activity.getString(R.string.doslink_pointer_cleared));
                            break;
                        default:
                            LargeScreen.doslinkSet("", "");
                            LargeScreen.save(activity);
                            activity.showAlert(activity.getString(R.string.doslink_cleared));
                            break;
                    }
                }).setNegativeButton(android.R.string.cancel, null).show();
    }

    private void saveDoslinkOutput() {
        String[] s = LargeScreen.doslinkStatus();
        if (s[1].isEmpty() || !new File(s[1]).isFile()) {
            activity.showAlert(activity.getString(R.string.doslink_no_output));
            return;
        }
        Intent intent = new Intent(Intent.ACTION_CREATE_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("application/octet-stream");
        intent.putExtra(Intent.EXTRA_TITLE, "doslink-output.dat");
        pick(intent, REQUEST_DOSLINK_SAVE);
    }

    // ---- the pickers answer
    boolean handles(int request) {
        return request >= REQUEST_LOAD_PROGRAM && request <= REQUEST_MOUNT_READ_ONLY + 1;
    }

    void onResult(int request, Intent data) {
        Uri uri = data.getData();
        try {
            switch (request) {
                case REQUEST_LOAD_PROGRAM: {
                    List<Uri> uris = new ArrayList<>();
                    ClipData clip = data.getClipData();
                    if (clip != null) for (int i = 0; i < clip.getItemCount(); i++) uris.add(clip.getItemAt(i).getUri());
                    else if (uri != null) uris.add(uri);
                    if (!uris.isEmpty()) runLoad(uris);
                    break;
                }
                case REQUEST_MOUNT_DRIVE:
                case REQUEST_MOUNT_DRIVE + 1:
                case REQUEST_MOUNT_READ_ONLY:
                case REQUEST_MOUNT_READ_ONLY + 1: {
                    if (uri == null) break;
                    boolean readOnly = request >= REQUEST_MOUNT_READ_ONLY;
                    int drive = 1 + request - (readOnly ? REQUEST_MOUNT_READ_ONLY : REQUEST_MOUNT_DRIVE);
                    String[] previous = drivePaths();
                    File image = stage(uri, "hpil", "hdrive" + drive + "-");
                    String error = LargeScreen.mountDrive(drive, image.getAbsolutePath(), readOnly);
                    if (error != null) {
                        HpilFiles.discard(dir("hpil"), image, drivePaths());
                        activity.showAlert(error, true);
                    } else saveDrives(previous);
                    drivesDialog();
                    break;
                }
                case REQUEST_EXPORT_DRIVE:
                case REQUEST_EXPORT_DRIVE + 1: {
                    if (uri == null) break;
                    int drive = 1 + request - REQUEST_EXPORT_DRIVE;
                    try {
                        byte[] image = LargeScreen.driveImage(drive);
                        if (image == null || image.length == 0) throw new IOException("No mounted disk");
                        try (OutputStream out = activity.getContentResolver().openOutputStream(uri, "wt")) {
                            if (out == null) throw new IOException("No output stream");
                            out.write(image);
                        }
                    } catch (IOException | RuntimeException | OutOfMemoryError e) {
                        activity.showAlert(activity.getString(R.string.hpil_export_failed), true);
                        break;
                    }
                    activity.showAlert(activity.getString(R.string.hpil_exported));
                    break;
                }
                case REQUEST_DOSLINK_INPUT: {
                    if (uri == null) break;
                    File in = copyIn(uri, dir("doslink"), "in-" + displayName(activity, uri));
                    File out = new File(dir("doslink"), "output.dat");
                    LargeScreen.doslinkSet(in.getAbsolutePath(), out.getAbsolutePath());
                    LargeScreen.save(activity);
                    activity.showAlert(activity.getString(R.string.doslink_ready));
                    break;
                }
                case REQUEST_DOSLINK_SAVE: {
                    if (uri == null) break;
                    String[] s = LargeScreen.doslinkStatus();
                    copyOut(new File(s[1]), uri);
                    activity.showAlert(activity.getString(R.string.doslink_saved));
                    break;
                }
                case REQUEST_FONT: {
                    if (uri == null) break;
                    // tried under another name, so that a file that is no font does not replace the font in use
                    File tried = copyIn(uri, dir("fonts"), "custom-font-new"), font = new File(dir("fonts"), "custom-font");
                    boolean ok = LargeScreen.setFont(LargeScreen.FONT_CUSTOM, tried.getAbsolutePath())
                            && tried.renameTo(font) && LargeScreen.setFont(LargeScreen.FONT_CUSTOM, font.getAbsolutePath());
                    if (!ok) tried.delete();
                    activity.showAlert(activity.getString(ok ? R.string.large_font_set : R.string.large_font_error));
                    LargeScreen.save(activity);
                    break;
                }
                default:
                    break;
            }
        } catch (IOException | SecurityException e) {
            activity.showAlert(activity.getString(R.string.message_file_not_read), true);
        }
    }
}
