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
import android.content.res.AssetManager;
import android.graphics.Bitmap;
import android.os.ParcelFileDescriptor;
import android.util.Log;

import java.io.File;
import java.io.FileOutputStream;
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
    public static native boolean getPort1Writable();
    public static native boolean getSoundEnabled();
    public static native int getGlobalColor();
    public static native int getMacroState();

    public static native void orientFace(boolean landscape);
    // A faceplate with both layouts: 1 the portrait one is shown, 2 the landscape one; else 0.
    public static native int getFaceOrientation();
    public static native int onFileNew(String kmlFilename, String kmlFolder);
    public static int onFileOpen(String filename, String kmlFolder) {
        if (!Family.opensStateFromDescriptor()) return openStateByPath(filename, kmlFolder);
        try (ParcelFileDescriptor pfd = StateFile.openRead(EmuApplication.getContext(), filename)) {
            return openStateFromFd(filename, kmlFolder, pfd.getFd());
        } catch (SecurityException e) {
            return -2;
        } catch (IOException | RuntimeException e) {
            Log.w("NativeLib", "Could not open calculator state", e);
            return 0;
        }
    }

    public static synchronized int onFileSave() {
        if (!Family.opensStateFromDescriptor()) return saveStateByPath();
        return onFileSaveAs(getCurrentFilename());
    }

    public static synchronized int onFileSaveAs(String filename) {
        if (!Family.opensStateFromDescriptor()) return saveStateAsByPath(filename);
        if (filename == null || filename.isEmpty() || !canSaveStateAs(filename)) return 0;
        byte[] tail = EmuApplication.getSettings().stateFileTail();
        if (tail == null || !StateFile.save(EmuApplication.getContext(), filename, tail)) return 0;
        if (!filename.equals(getCurrentFilename())) setSavedStateFilename(filename);
        return 1;
    }

    /** Writes the calculator, which has no file name, to a private file. It stays unnamed. */
    static synchronized boolean keepUnsavedState(String path) {
        byte[] tail = EmuApplication.getSettings().stateFileTail();
        if (tail == null) return false;
        if (Family.opensStateFromDescriptor()) return StateFile.save(EmuApplication.getContext(), path, tail);
        File staged = new File(path + ".tmp");
        staged.delete();
        try {
            if (!writeStateCopy(staged.getPath())) return false;
            try (FileOutputStream out = new FileOutputStream(staged, true)) {
                out.write(tail);
                out.getFD().sync();
            }
            return staged.renameTo(new File(path));
        } catch (IOException e) {
            Log.w("NativeLib", "Could not keep the unsaved calculator", e);
            return false;
        } finally {
            staged.delete();
        }
    }

    /** Writes the open calculator, also one with a file name, to a private file. It keeps its name. */
    static synchronized boolean keepState(String path) {
        String name = getCurrentFilename();
        if (name == null || name.isEmpty() || Family.opensStateFromDescriptor()) return keepUnsavedState(path);
        setStatePath("");
        try {
            return keepUnsavedState(path);
        } finally {
            setStatePath(name);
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

    // Emu28+, 42+, 48+: the core opens and saves the state file by its path.
    private static native int openStateByPath(String filename, String kmlFolder);
    private static native int saveStateByPath();
    private static native int saveStateAsByPath(String newFilename);
    private static native boolean writeStateCopy(String filename);
    private static native void setStatePath(String filename);
    // Emu71+: the file is handed over as a descriptor.
    private static native int openStateFromFd(String filename, String kmlFolder, int fd);
    static native boolean writeStateToFd(int fd);
    static native boolean isStateFdReadWrite(int fd);
    private static native boolean canSaveStateAs(String filename);
    private static native void setSavedStateFilename(String filename);
    public static native int onFileClose();
    public static native int onObjectLoad(String filename);

    public static native String[] getObjectsToSave();
    public static native int onObjectSave(String filename, boolean[] objectsToSaveItemChecked);
	public static native void onViewCopy(Bitmap bitmapScreen);
	public static native void onStackCopyVisible();
    public static native void onStackCopy();
    public static native void onStackPaste();
    public static native void onViewReset();
    /** 1 if applied, -1 if the previous face is still active, 0 if the document was lost. */
    public static native int onViewScript(String kmlFilename, String kmlFolder);
    public static native void onBackupSave();
    public static native void onBackupRestore();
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
