#!/usr/bin/env python3
"""Paste and Load Program of several lines, with the real LoadGuard.java and small stand-ins for Android and the calculator:
when the calculator cannot be kept first, the user is asked before anything goes in, and is told afterwards."""
import subprocess, sys, tempfile
from pathlib import Path

GUARD = Path(__file__).resolve().parents[1] / "app/src/main/java/org/emulator/calculator/LoadGuard.java"
STUBS = {
    "android.app.Activity": "public class Activity extends android.content.Context { public boolean isDestroyed() { return false; } }",
    "android.content.ContentResolver": "public class ContentResolver { public java.io.InputStream openInputStream(android.net.Uri u) { return new java.io.ByteArrayInputStream(new byte[1]); } }",
    "android.content.DialogInterface": "public interface DialogInterface { interface OnClickListener { void onClick(DialogInterface d, int which); } interface OnCancelListener { void onCancel(DialogInterface d); } }",
    "android.content.Context": """public class Context {
        public static java.io.File dir;
        public java.io.File getNoBackupFilesDir() { return dir; }
        public ContentResolver getContentResolver() { return new ContentResolver(); }
        public String getString(int id, Object... with) { return "text " + id; } }""",
    "android.net.Uri": "public class Uri { public static Uri parse(String s) { return new Uri(); } }",
    "android.util.Log": "public class Log { public static int w(String t, String m) { return 0; } public static int w(String t, String m, Throwable e) { return 0; } }",
    "org.emulator.calculator.Settings": "class Settings { boolean autosave; public boolean getBoolean(String k, boolean d) { return autosave; } boolean saveApplicationSettingsNow() { return true; } }",
    "org.emulator.calculator.EmuApplication": "class EmuApplication { static final Settings settings = new Settings(); static Settings getSettings() { return settings; } }",
    "org.emulator.calculator.Family": 'class Family { static String id() { return "f71"; } }',
    "org.emulator.calculator.NativeLib": """class NativeLib {
        static boolean room; static int files; static String name;
        static boolean isDocumentAvailable() { return true; }
        static String getCurrentFilename() { return name; }
        static int onFileSave() { files++; return room ? 1 : 0; }
        static boolean keepState(String path) { return room; } }""",
    "org.emulator.calculator.UnsavedState": """class UnsavedState { static boolean keptInstead;
        static java.io.File file(android.content.Context c) { return new java.io.File(android.content.Context.dir, "unsaved"); }
        static boolean isAhead() { return false; } }""",
    "org.emulator.calculator.FailedSave": """class FailedSave { static int told;
        static void saved(android.content.Context c) {} static void whileOpen(android.app.Activity a) { told++; } }""",
    "org.emulator.calculator.OpenCalculator": "class OpenCalculator { static android.content.DialogInterface.OnClickListener only(android.app.Activity a, android.content.DialogInterface.OnClickListener l) { return l; } }",
    "org.emulator.calculator.LargeScreen": "class LargeScreen { static void abandonLoad(boolean b) {} }",
    "org.emulator.calculator.Main": """public class Main {
        static void check(boolean ok, String what) { if (!ok) throw new AssertionError(what); }
        public static void main(String[] args) throws Exception {
            android.content.Context.dir = new java.io.File(args[0]);
            java.io.File note = new java.io.File(args[0], "load-f71.note");
            for (boolean paste : new boolean[]{true, false}) for (boolean autosave : new boolean[]{true, false})
                for (String name : new String[]{"content://file", ""}) for (boolean room : new boolean[]{true, false}) {
                    String what = (paste ? "Paste" : "Load Program") + ", Auto Save " + autosave + ", file " + !name.isEmpty() + ", room " + room + ": ";
                    android.app.AlertDialog.yes = null;
                    FailedSave.told = NativeLib.files = 0;
                    EmuApplication.settings.autosave = autosave;
                    NativeLib.name = name;
                    NativeLib.room = room;
                    java.util.concurrent.CountDownLatch in = new java.util.concurrent.CountDownLatch(1);
                    android.app.Activity activity = new android.app.Activity();
                    LoadGuard.start(activity, paste, true, "P", in::countDown);
                    check(LoadGuard.running() == room, what + (room ? "it starts" : "nothing goes in before the answer"));
                    check((android.app.AlertDialog.yes != null) == !room, what + (room ? "no question" : "the user is asked"));
                    if (!room) android.app.AlertDialog.yes.onClick(null, -1);
                    check(in.await(10, java.util.concurrent.TimeUnit.SECONDS), what + "the lines go in");
                    LoadGuard.finished(activity, null);
                    check(FailedSave.told == (room ? 0 : 1), what + (room ? "nothing to tell" : "the user is told"));
                    check(!note.exists(), what + "no note is left");
                    check(autosave && !name.isEmpty() || NativeLib.files == 0, what + "the file is left alone");
                }
        } }""",
}
BUILDER = ["setTitle(int t)", "setTitle(String t)", "setMessage(int t)", "setMessage(String t)", "setOnCancelListener(android.content.DialogInterface.OnCancelListener l)",
           "setNegativeButton(int t, android.content.DialogInterface.OnClickListener l)"]
STUBS["android.app.AlertDialog"] = ("public class AlertDialog { public static android.content.DialogInterface.OnClickListener yes; public static class Builder { public Builder(android.content.Context c) {}"
    + "".join(f" public Builder {b} {{ return this; }}" for b in BUILDER)
    + " public Builder setPositiveButton(int t, android.content.DialogInterface.OnClickListener l) { yes = l; return this; } public AlertDialog show() { return null; } } }")

with tempfile.TemporaryDirectory() as folder:
    folder = Path(folder)
    source = GUARD.read_text(encoding="utf-8")
    names = {kind: sorted(set(__import__("re").findall(r"(?<!android\.)R\." + kind + r"\.(\w+)", source))) for kind in ("string",)}
    STUBS["org.emulator.seventy.one.R"] = "public class R { public static class string { " + "".join(
        f"public static final int {n} = {i}; " for i, n in enumerate(names["string"])) + "} }"
    STUBS["android.R"] = "public class R { public static class string { public static final int ok = 1, cancel = 2, yes = 3, no = 4; } }"
    files = [GUARD]
    for name, text in STUBS.items():
        package, _, short = name.rpartition(".")
        path = folder / "src" / package / (short + ".java")
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(f"package {package};\n{text}\n")
        files.append(path)
    (folder / "data").mkdir()
    subprocess.run(["javac", "-nowarn", "-d", folder / "classes", *files], check=True)
    result = subprocess.run(["java", "-cp", folder / "classes", "org.emulator.calculator.Main", folder / "data"])
    if result.returncode:
        sys.exit("FAILED")
print("LoadGuard: a calculator that cannot be kept is asked about and told, 16 cases")
