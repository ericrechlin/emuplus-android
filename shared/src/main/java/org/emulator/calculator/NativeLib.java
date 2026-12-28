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

package org.emulator.calculator;

import android.app.Activity;
import android.content.Context;
import android.content.res.AssetManager;
import android.graphics.Bitmap;
import android.os.ParcelFileDescriptor;
import android.util.Log;

import java.io.IOException;

/**
 * The Java side of the emulator engine. Every family runs in its own process and loads only its own library
 * (libnative-f48.so ...), so the four engines can share this one class: each library exports the JNI functions it
 * has, and a method that a family does not have is never called in its process.
 */
public class NativeLib {
    public static native boolean supportsSdCard();
    public static native String getSdCard();
    public static native boolean changeSdCard(String path, int createMegabytes);

    public static native void setExpandedKeyTargets(boolean enabled);

    static {
        System.loadLibrary(Family.libraryName());
    }

    static final int CALLBACK_TYPE_INVALIDATE = 0;
    static final int CALLBACK_TYPE_WINDOW_RESIZE = 1;

    public static native void start(AssetManager mgr, Activity activity);
    /** Emu28+: the same with the folder of the calculator files. */
    public static native void start(AssetManager mgr, Activity activity, String directory);
    public static native void stop();
    public static native void changeBitmap(Bitmap bitmapMainScreen);
    public static native void draw();
    public static native boolean buttonDown(int x, int y);
    public static native void buttonUp(int x, int y);
    public static native int touchDown(int x, int y);
    public static native void releaseButton(int button);
    /** Emu71+: what {@link #touchDown} would press there, without pressing it. */
    public static native int touchTarget(int x, int y);
    public static native void keyDown(int virtKey);
    public static native void keyUp(int virtKey);


    public static native boolean isDocumentAvailable();
    public static native String getCurrentFilename();
    public static native int getCurrentModel();
    public static native boolean isBackup();
    public static native String getKMLLog();
    public static native String getKMLTitle();
	public static native String getCurrentKml();
	public static native void setCurrentKml(String currentKml);
	public static native String getEmuDirectory();
	public static native void setEmuDirectory(String emuDirectory);
    public static native boolean getPort1Plugged();
    // Emu48+ only: the RAM card in Port 2 (the other calculators have no such card)
    public static native boolean getPort2Plugged();
    public static native boolean getPort2Writable();
    /** HP 48 settings. 1 requests confirmation, 0 applied, -1 failed, -2 still busy. */
    public static native int changeCards(int port1, int port2, String file, boolean confirmed, boolean begin);
    /** True, once, after a save with which the file of the card in Port 2 refused what was to be written. */
    public static boolean takePort2CardFailure() {
        return CardFile.takeFailure();
    }
    /** Emu48+: the name of the card in port 2, null without one. */
    static native String getPort2File();
    /** Emu48+: hands the card in port 2 to CardFile.keep(). */
    static native boolean keepPort2Card();
    /** Emu48+: the calculator goes on with the card as it is, also when it is plugged again from another file. */
    public static native void port2CardIsCurrent();
    /** Emu48+: the previous card name if a change was refused, null otherwise. */
    public static native String takePort2ChangeFailure();
    public static native boolean getPort1Writable();
    public static native boolean getSoundEnabled();
    public static native int getGlobalColor();
    public static native int getMacroState();

    public static native void orientFace(boolean landscape);
    // A faceplate with both layouts: 1 the portrait one is shown, 2 the landscape one; else 0.
    public static native int getFaceOrientation();
    public static int onFileNew(String kmlFilename, String kmlFolder) {
        StackPaste.calculatorIsReplaced();
        int result = newCalculator(kmlFilename, kmlFolder);
        if (result > 0) {
            OpenCalculator.is(null);
            UnsavedState.isAhead(false);
            saveNotSeen = false;
        }
        return result;
    }
    private static native int newCalculator(String kmlFilename, String kmlFolder);
    public static int onFileOpen(String filename, String kmlFolder) {
        StackPaste.calculatorIsReplaced();
        String copy = StateFile.recoveryPath(EmuApplication.getContext(), filename);
        String source = copy == null ? filename : copy;
        int result;
        byte[] read = copy == null ? StateFile.digest(EmuApplication.getContext(), filename) : null;
        try {
            if (Family.opensStateFromDescriptor()) {
                try (ParcelFileDescriptor pfd = StateFile.openRead(EmuApplication.getContext(), source)) {
                    result = openStateFromFd(source, kmlFolder, pfd.getFd());
                }
            } else {
                opening = filename;
                result = openStateByPath(source, kmlFolder);
            }
            if (UnsavedState.isFile(EmuApplication.getContext(), filename)) UnsavedState.known(result > 0);
            if (result > 0) {
                Context context = EmuApplication.getContext();
                boolean kept = copy == null && UnsavedState.isFile(context, filename);
                OpenCalculator.is(kept ? UnsavedState.tokenOf(context) : copy == null ? StateFile.tokenOf(context, filename, read) : null);
                UnsavedState.isAhead(kept);
                saveNotSeen = false;
                if (copy == null) StateFile.isOpen(context, filename, read);
            }
            // The provider may now hold another calculator under the same address.
            if (result > 0 && copy != null) setStateFilename("");
            return result;
        } catch (SecurityException e) {
            return -2;
        } catch (IOException | RuntimeException e) {
            Log.w("NativeLib", "Could not open calculator state", e);
            return 0;
        }
    }

    private static String opening;
    // Check the actual address in JNI modified UTF-8 before writing even a staged copy.
    private static native boolean canSaveStateAs(String filename);

    /** Called by Emu28+ while it opens a state with lost memory, before the calculator runs. False: it is not opened. */
    private static boolean keepOriginal(String path) {
        return KeptOriginal.keep(EmuApplication.getContext(), path, opening);
    }

    /** The file was changed by another app, or that cannot be told. It stays as it is, and the calculator goes on without a file; the user is told. */
    public static final int FILE_CHANGED = 2;

    /** 1: saved, 0: not saved, or FILE_CHANGED. */
    public static synchronized int onFileSave() {
        Context context = EmuApplication.getContext();
        String name = getCurrentFilename();
        int change = name == null || name.isEmpty() ? StateFile.UNCHANGED : StateFile.compare(context, name);
        boolean copyMade = false;
        if (change == StateFile.UNCHANGED) {
            // Emu71+ writes the new state straight into the document of a provider; the others have made a copy by then
            boolean kept = Family.opensStateFromDescriptor() && name != null && name.startsWith("content:")
                    && keepState(UnsavedState.file(context).getAbsolutePath());
            if (saveAs(name, true)) {
                if (!UnsavedState.isAhead()) UnsavedState.fileHasIt(context);
                return 1;
            }
            UnsavedState.keptInstead = false;
            if (name == null || name.isEmpty()) return 0;
            change = StateFile.compare(context, name);
            copyMade = StateFile.copyMade();
            if (change != StateFile.CHANGED) {
                if (StateFile.copied()) {       // that is the newest one now
                    UnsavedState.dropOlder(context);
                    kept = true;
                }
                UnsavedState.keptInstead = kept || keepState(UnsavedState.file(context).getAbsolutePath());
                return 0;
            }
            // another app has written it while we saved
        }
        setStateFilename("");
        if (!keepState(UnsavedState.file(context).getAbsolutePath())) {
            setStateFilename(name);
            if (copyMade) UnsavedState.dropOlder(context);
            return 0;
        }
        if (copyMade) StateFile.dropCopy(context, name);
        saveNotSeen = false;            // it has no file now
        KeptCalculator.fileChanged(context, name, change == StateFile.UNKNOWN);
        return FILE_CHANGED;
    }

    /** Saves the calculator with its settings. */
    public static synchronized int onFileSaveAs(String filename) {
        return saveAs(filename, false) ? 1 : 0;
    }

    private static boolean saveNotSeen;

    /** Does the file still not show what was last saved to it? */
    static synchronized boolean isSaveNotSeen() {
        Context context = EmuApplication.getContext();
        if (saveNotSeen && StateFile.isSeen(context, getCurrentFilename())) {
            saveNotSeen = false;
            UnsavedState.fileHasIt(context);
        }
        return saveNotSeen;
    }

    /** @param ownOnly not over a file that another app has changed */
    private static boolean saveAs(String filename, boolean ownOnly) {
        if (filename == null || filename.isEmpty()) return false;
        if (!canSaveStateAs(filename)) return false;
        byte[] tail = EmuApplication.getSettings().stateFileTail();
        if (tail == null) {
            if (Family.opensStateFromDescriptor()) return false;
            tail = new byte[0];     // too many settings: the calculator is saved without them
        }
        if (!save(filename, tail, ownOnly)) return false;
        if (!filename.equals(getCurrentFilename())) setStateFilename(filename);
        saveNotSeen = StateFile.notSeen();
        if (saveNotSeen) {
            // Until the file shows it, the next start opens the private copy.
            Context context = EmuApplication.getContext();
            boolean copyMade = StateFile.copyMade() && !Family.opensStateFromDescriptor();
            if (keepState(UnsavedState.file(context).getAbsolutePath())) {
                if (copyMade) StateFile.dropCopy(context, filename);
            } else if (Family.opensStateFromDescriptor()) UnsavedState.isAhead(true);       // the copy of a moment ago
        }
        // The card in port 2 only now: until the calculator is in its file, the private copies belong together.
        if (Family.is48()) CardFile.save();
        return true;
    }

    /** Writes the open calculator to a private file. It keeps its name, or stays without one. */
    static synchronized boolean keepState(String path) {
        byte[] tail = EmuApplication.getSettings().stateFileTail();
        return tail != null && save(path, tail, false);
    }

    private static boolean save(String name, byte[] tail, boolean ownOnly) {
        try {
            return StateFile.save(EmuApplication.getContext(), name, tail, ownOnly);
        } finally {
            if (Family.is48()) endStateCopy(false);     // nothing is left to do when the state got into its place
        }
    }

    /**
     * The state being saved is now the one the next start opens. The HP 49G and 50g write the changes of the user's Flash
     * ROM file at this moment and no other, so that the two always belong together.
     */
    static void stateIsInPlace() {
        if (Family.is48()) endStateCopy(true);
    }

    /** Emu28+, 42+, 48+: writes the open calculator, without its settings, to a private file. It keeps its name. */
    static synchronized boolean writeStateToPath(String path) {
        String name = getCurrentFilename();
        setStatePath("");
        try {
            return writeStateCopy(path);
        } finally {
            setStatePath(name == null ? "" : name);
        }
    }

    /** After opening a private copy: the calculator has the file name it had before, "" for none. */
    public static void setStateFilename(String name) {
        if (Family.opensStateFromDescriptor()) setSavedStateFilename(name);
        else setStatePath(name);
    }

    public static boolean hasStateFileRecovery(String filename) {
        return filename != null && StateFile.hasRecovery(EmuApplication.getContext(), filename);
    }

    // Emu28+, 42+, 48+: the core opens the state file by its path, and writes it to a private file.
    private static native int openStateByPath(String filename, String kmlFolder);
    private static native boolean writeStateCopy(String filename);

    /** Only Emu48+. */
    private static native void endStateCopy(boolean inPlace);

    /**
     * Only Emu48+: the flash memory is not what the user's Flash ROM file holds. The file must not be let go then, by
     * another faceplate, another Flash ROM file or Close.
     * @param tryToWrite first writes what is missing; without it a change that was never tried counts as well
     */
    public static native boolean isFlashOnlyInMemory(boolean tryToWrite);
    /** Only Emu48+: before the file is let go although it does not have everything. */
    public static native void giveUpFlashChanges();
    /** Emu48+: where the flash memory is kept while the user's Flash ROM file is being changed. */
    public static native void setFlashCopy(String filename);
    /** Only Emu48+: all of the flash memory, as a new Flash ROM file. */
    public static native boolean writeFlashCopy(String path);
    private static native void setStatePath(String filename);
    // Emu71+: the file is handed over as a descriptor.
    private static native int openStateFromFd(String filename, String kmlFolder, int fd);
    static native boolean writeStateToFd(int fd);
    static native boolean isStateFdReadWrite(int fd);
    private static native void setSavedStateFilename(String filename);
    public static native int onFileClose();
    /** HP-28C: the paste or the object needs more memory than is free before the calculator collects its garbage. Nothing was changed. */
    public static final int NO_ROOM = -2;
    public static native int onObjectLoad(String filename);
    /** HP-42S only, after the user approves a non-native program. */
    public static native int loadConfirmedRaw(String filename);

    public static native String[] getObjectsToSave();
    public static native int onObjectSave(String filename, boolean[] objectsToSaveItemChecked);
	public static native void onViewCopy(Bitmap bitmapScreen);
	public static native void onStackCopyVisible();
    public static native void onStackCopy();
    /** Emu28+, 42+, 48+: can the engine take a paste now? See StackPaste. */
    static native boolean isResting();
    /** 1: pasted, or not known; 0: the engine has not taken it; -1: it has told the user itself that it is busy; NO_ROOM. */
    static native int pasteStack(String text);
    public static native void onViewReset();
    /** 1 if applied, -1 if the previous face is still active, 0 if the document was lost. */
    public static native int onViewScript(String kmlFilename, String kmlFolder);
    /** After a new start of the engine: the calculator that is still open goes on with the faceplate that is still loaded. */
    static native boolean showOpenCalculator();
    public static native void onBackupSave();
    public static native void onBackupRestore();

    /** Return true if the backup belonged to a different file and now needs Save As. */
    public static synchronized boolean restoreBackup() {
        String previous = getCurrentFilename();
        StackPaste.calculatorIsReplaced();
        onBackupRestore();
        if (!isDocumentAvailable() || previous.equals(getCurrentFilename())) return false;
        setStateFilename("");
        // Do not discard the previous private copy until the restored calculator is safely written.
        EmuApplication.getSettings().putString("lastDocument", "");
        return true;
    }
    public static native void onBackupDelete();

    public static native void onToolMacroNew(String filename);
    public static native void onToolMacroPlay(String filename);
    public static native void onToolMacroStop();

	public static native boolean onLoadFlashROM(String filename);

    public static native void setConfiguration(String key, int isDynamic, int intValue1, int intValue2, String stringValue);
    public static native boolean isPortExtensionPossible();
    public static native int getState();
    public static native int getScreenPositionX();
    public static native int getScreenPositionY();
    public static native int getScreenWidth();
    public static native int getScreenHeight();
    public static native int getScreenWidthNative();
	public static native int getScreenHeightNative();
	public static native int getLCDBackgroundColor();
    static native boolean renderLcdGrid(Bitmap output, int width, int height, int[] dots,
                                        int cols, int rows, int faceColor, boolean gaps);
    /** Emu42+: pixel borders on a digit-cell LCD: the lines between the dots show the face. */
    public static native void setLcdGaps(boolean on);


    // Emu71+
    public static native void setPhotoAssets(AssetManager assets);
    public static native void setFaceResolution(int width, int height);
    public static native boolean keyTap(int virtKey, boolean shift);
    /** Emu71+: the ROM's key scan has stored the keyboard as it is now. */
    public static native boolean keyboardTaken();
    /** Emu28+, Emu42+, Emu48+: goes on with the keys that wait for the calculator; true if some are left. */
    public static native boolean keyboardStep();
    /** Emu71+: the ROM is about to scan the keyboard, or does it now. */
    public static native boolean keyboardScanning();
    /** Emu71+: a new calculator has not come to its first pause, where it shows Memory Lost; false after 10 seconds. */
    public static native boolean calculatorStarting();
    // Emu42+
    public static final int OBJECT_TRANSFER = 1;
    public static final int STACK_COPY = 2;
    public static final int STACK_PASTE = 4;
    public static native int getModelCapabilities();
    public static native String getVisibleDisplay();
    public static native void renderFace(Bitmap bitmap);
    public static native boolean setKmlLocation(String filename, String folder);
    public static native void setSkinRoots(String adaptive, String photo);
    public static native void setViewport(int width, int height);
    // Emu28+
    public static native String getVisibleLcdText();

	static final int EV_RXCHAR = 0x0001;
	static final int EV_TXEMPTY = 0x0004;
	static final int EV_ERR = 0x0080;
	public static native void commEvent(int commId, int eventMask);
}
