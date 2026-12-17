package org.emu48.plus.tests;

import android.app.Activity;
import android.app.Dialog;
import android.app.Instrumentation;
import android.app.UiAutomation;
import android.content.ClipboardManager;
import android.content.Context;
import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.Rect;
import android.os.Bundle;
import android.os.SystemClock;
import android.view.View;
import android.view.ViewGroup;
import android.view.Window;
import android.view.WindowInsets;
import android.view.accessibility.AccessibilityNodeInfo;
import android.widget.ListView;
import java.io.*;
import java.lang.reflect.*;
import java.util.concurrent.Callable;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.FutureTask;
import java.util.concurrent.TimeUnit;

/** Runs against the installed release through its activity, chooser, keyboard, and state APIs. */
public class DeviceChecks extends Instrumentation {
    private Bundle arguments;
    private Activity activity;
    private Class<?> emulator;
    private File output;

    @Override public void onCreate(Bundle args) { arguments=args; start(); }

    private Object call(Object target, Class<?> type, String method, Class<?>[] parameters, Object... args) throws Exception {
        Method m=type.getDeclaredMethod(method,parameters);
        m.setAccessible(true);
        return m.invoke(target,args);
    }
    private Object core(String method) throws Exception { return call(null,emulator,method,new Class<?>[0]); }
    private <T> T ui(Callable<T> work) throws Exception {
        FutureTask<T> f=new FutureTask<>(work);
        runOnMainSync(f);
        return f.get();
    }
    private void require(boolean condition,String message) { if (!condition) throw new AssertionError(message); }
    private void awaitUi(String description, Callable<Boolean> ready) throws Exception {
        waitUntil(description, () -> ui(ready));
    }
    private void waitUntil(String description, Callable<Boolean> ready) throws Exception {
        long deadline = SystemClock.uptimeMillis() + 12000;
        do {
            if (ready.call()) return;
            SystemClock.sleep(50);
        } while (SystemClock.uptimeMillis() < deadline);
        throw new AssertionError("Timed out waiting for " + description);
    }
    private Dialog chooser() throws Exception {
        Field field=activity.getClass().getDeclaredField("picker");
        field.setAccessible(true);
        return (Dialog)field.get(activity);
    }
    private void screenshot(String name) throws Exception {
        screenshot(name,activity.getWindow());
    }
    private void screenshot(String name, Window window) throws Exception {
        View decor = ui(window::getDecorView);
        awaitUi(name+" window", () -> decor.hasWindowFocus() && decor.isLaidOut() && !decor.isLayoutRequested());
        // Let the requested layout or LCD update draw before copying the window.
        CountDownLatch drawn = new CountDownLatch(1);
        decor.postOnAnimation(() -> decor.postOnAnimation(drawn::countDown));
        require(drawn.await(10, TimeUnit.SECONDS), "draw "+name);
        Bitmap bmp;
        if (android.os.Build.VERSION.SDK_INT >= 26) {
            bmp=Bitmap.createBitmap(decor.getWidth(),decor.getHeight(),Bitmap.Config.ARGB_8888);
            java.util.concurrent.CompletableFuture<Integer> copy=new java.util.concurrent.CompletableFuture<>();
            android.view.PixelCopy.request(window,bmp,copy::complete,new android.os.Handler(activity.getMainLooper()));
            require(copy.get(15,TimeUnit.SECONDS)==android.view.PixelCopy.SUCCESS,"copy "+name);
        } else {
            bmp=getUiAutomation().takeScreenshot();
        }
        try (FileOutputStream out=new FileOutputStream(new File(output,name+".png"))) {
            require(bmp != null && bmp.compress(Bitmap.CompressFormat.PNG,100,out),"screenshot "+name);
        }
    }
    private void waitForLcd() throws Exception {
        Field viewField=activity.getClass().getDeclaredField("mainScreenView");
        viewField.setAccessible(true);
        Object view=viewField.get(activity);
        Field bitmapField=view.getClass().getDeclaredField("bitmapMainScreen");
        bitmapField.setAccessible(true);
        awaitUi("visible LCD text", () -> {
            Bitmap bitmap=(Bitmap)bitmapField.get(view);
            int x=(int)core("getScreenPositionX"), y=(int)core("getScreenPositionY");
            int w=(int)core("getScreenWidth"), h=(int)core("getScreenHeight");
            if (bitmap == null || x < 0 || y < 0 || x+w > bitmap.getWidth() || y+h > bitmap.getHeight())
                return false;
            int min=255,max=0;
            for (int row=y+1; row<y+h-1; row+=3) {
                for (int col=x+1; col<x+w-1; col+=3) {
                    int green=android.graphics.Color.green(bitmap.getPixel(col,row));
                    min=Math.min(min,green);
                    max=Math.max(max,green);
                    if (max-min>50) return true;
                }
            }
            return false;
        });
    }
    private void openPicker() throws Exception {
        ui(() -> call(activity,activity.getClass(),"showKMLPicker",new Class<?>[]{boolean.class},false));
    }
    private ListView currentPicker() throws Exception {
        return (ListView)invoke(chooser(),"getListView");
    }
    private void select(String title,String file) throws Exception {
        ui(()->{
            ListView list=currentPicker();
            for (int i=0;i<list.getCount();i++) {
                if (title.equals(list.getAdapter().getItem(i))) {
                    list.performItemClick(null,i,list.getItemIdAtPosition(i));
                    return null;
                }
            }
            throw new AssertionError("Missing "+title);
        });
        // Every new document offers to save. Click once, then wait for the window to close.
        if (android.os.Build.VERSION.SDK_INT >= 29) {
            awaitUi("new document save prompt", () -> {
                for (View window : android.view.inspector.WindowInspector.getGlobalWindowViews()) {
                    View cancel=window.findViewById(android.R.id.button2);
                    if (cancel != null && cancel.isShown()) return cancel.performClick();
                }
                return false;
            });
        } else {
            // Accessibility queries must leave the main thread free to service them.
            String cancel=activity.getString(android.R.string.no);
            waitUntil("new document save prompt", () -> {
                AccessibilityNodeInfo root=getUiAutomation().getRootInActiveWindow();
                if (root == null || !activity.getPackageName().contentEquals(root.getPackageName())) return false;
                for (AccessibilityNodeInfo node : root.findAccessibilityNodeInfosByText(cancel)) {
                    if (cancel.equalsIgnoreCase(String.valueOf(node.getText())))
                        return node.performAction(AccessibilityNodeInfo.ACTION_CLICK);
                }
                return false;
            });
        }
        awaitUi("calculator focus", activity::hasWindowFocus);
        require(file.equals(core("getCurrentKml")) && Boolean.TRUE.equals(core("isDocumentAvailable")), "load "+file+" "+core("getKMLLog"));
    }
    private void key(int code) throws Exception {
        // KeyboardEvent in the core already holds each key state for dwKeyMinDelay.
        ui(()->call(null,emulator,"keyDown",new Class<?>[]{int.class},code));
        ui(()->call(null,emulator,"keyUp",new Class<?>[]{int.class},code));
    }
    private void waitForIdleCpu() throws Exception {
        Class<?> debugger = getTargetContext().getClassLoader().loadClass("org.emulator.calculator.DebuggerNative");
        int shutdown = debugger.getField("REG_SHUTDN").getInt(null);
        awaitUi("calculator ready for input", () -> {
            int[] regs = (int[])call(null,debugger,"dbgGetRegs",new Class<?>[0]);
            return regs != null && regs[shutdown] != 0;
        });
    }
    private String stack() throws Exception {
        return ui(()->{
            ClipboardManager clip=(ClipboardManager)activity.getSystemService(Context.CLIPBOARD_SERVICE);
            // Both ROMs compute 5. Do not let a failed copy reuse the GX result on the SX.
            clip.setPrimaryClip(android.content.ClipData.newPlainText("stack",""));
            core("onStackCopy");
            require(clip.hasPrimaryClip(), "empty stack clipboard, activity focused=" + activity.hasWindowFocus());
            return clip.getPrimaryClip().getItemAt(0).coerceToText(activity).toString().trim();
        });
    }
    private void arithmetic(String model,boolean state) throws Exception {
        // A new HP 48 asks whether to recover memory. Select NO, then clear the startup message.
        key(117);
        waitForIdleCpu();
        key(27);
        key('2'); key(13); key('3'); key(0x6b);
        waitForIdleCpu();
        screenshot(model+"-arithmetic");
        String result=stack();
        require(result.equals("5") || result.equals("5."),model+" 2 ENTER 3 + = "+result);
        if (!state) return;
        String folder=(String)core("getEmuDirectory");
        String path=new File(getTargetContext().getFilesDir(),"roundtrip.e48").getAbsolutePath();
        require((int)ui(()->call(null,emulator,"onFileSaveAs",new Class<?>[]{String.class},path))>0,"save");
        key('8'); key(13);
        String changed=stack();
        require(changed.equals("8") || changed.equals("8."),"stack after 8 ENTER: "+changed);
        ui(()->core("onFileClose"));
        require((int)ui(()->call(null,emulator,"onFileOpen",new Class<?>[]{String.class,String.class},path,folder))>0,"restore");
        require(stack().equals(result),"restored stack");
        screenshot("state-restored");
    }
    private void shellPackage(String command) throws Exception {
        android.os.ParcelFileDescriptor fd=getUiAutomation().executeShellCommand(command);
        try (BufferedReader in=new BufferedReader(new InputStreamReader(new android.os.ParcelFileDescriptor.AutoCloseInputStream(fd)))) {
            String response=in.readLine();
            require("Success".equals(response),command+" returned "+response);
        }
    }
    private void waitCount(int count) throws Exception {
        awaitUi(count+" chooser entries", () -> chooser().isShowing() && currentPicker().getCount()==count);
    }

    // The installed app supplies AndroidX. The checks APK needs only android.jar.
    private Object invoke(Object target, String method) throws Exception {
        return target.getClass().getMethod(method).invoke(target);
    }
    private Object openScreen(String method) throws Exception {
        call(activity,activity.getClass(),method,new Class<?>[0]);
        Object manager=invoke(activity,"getSupportFragmentManager");
        invoke(manager,"executePendingTransactions");
        Class<?> dialog=emulator.getClassLoader().loadClass("androidx.fragment.app.DialogFragment");
        for (Object fragment : (java.util.List<?>)invoke(manager,"getFragments")) {
            if (!dialog.isInstance(fragment)) continue;
            Dialog shown=(Dialog)invoke(fragment,"getDialog");
            if (shown!=null && shown.isShowing()) return fragment;
        }
        throw new AssertionError("No dialog for "+method);
    }
    private Rect safeBounds(View decor) {
        WindowInsets insets=decor.getRootWindowInsets();
        if (insets==null) return null;
        int w=decor.getWidth(), h=decor.getHeight();
        if (android.os.Build.VERSION.SDK_INT>=30) {
            android.graphics.Insets bars=insets.getInsets(WindowInsets.Type.systemBars() | WindowInsets.Type.displayCutout());
            return new Rect(bars.left,bars.top,w-bars.right,h-bars.bottom);
        }
        Rect safe=new Rect(insets.getSystemWindowInsetLeft(),insets.getSystemWindowInsetTop(),
                w-insets.getSystemWindowInsetRight(),h-insets.getSystemWindowInsetBottom());
        if (android.os.Build.VERSION.SDK_INT>=28 && insets.getDisplayCutout()!=null) {
            android.view.DisplayCutout cutout=insets.getDisplayCutout();
            require(safe.intersect(cutout.getSafeInsetLeft(),cutout.getSafeInsetTop(),
                    w-cutout.getSafeInsetRight(),h-cutout.getSafeInsetBottom()),"No safe area");
        }
        return safe;
    }
    // Android 15 draws full-window dialogs edge to edge, including their title bars.
    private void checkInsets(String orientation) throws Exception {
        int toolbar=activity.getResources().getIdentifier("my_toolbar","id",activity.getPackageName());
        for (String method : new String[]{"OnSettings","OnAbout","OnTopics","OnViewPrinter","OnToolDebug"}) {
            String name=method+"-"+orientation;
            Object fragment=ui(() -> openScreen(method));
            try {
                Window window=ui(() -> ((Dialog)invoke(fragment,"getDialog")).getWindow());
                awaitUi(name+" layout", () -> {
                    View decor=window.getDecorView();
                    if (!decor.hasWindowFocus() || !decor.isLaidOut() || decor.isLayoutRequested()) return false;
                    Rect safe=safeBounds(decor);
                    if (safe==null) return false;
                    View header=method.equals("OnToolDebug") ? ((ViewGroup)invoke(fragment,"getView")).getChildAt(0)
                            : decor.findViewById(toolbar);
                    require(header!=null && header.isShown() && header.getWidth()>0 && header.getHeight()>0,
                            "Missing header in "+name);
                    int[] at=new int[2];
                    header.getLocationInWindow(at);
                    Rect bar=new Rect(at[0],at[1],at[0]+header.getWidth(),at[1]+header.getHeight());
                    require(safe.contains(bar),name+" header "+bar+" outside "+safe);
                    return true;
                });
                if ("true".equals(arguments.getString("screenInsets"))) screenshot(name,window);
            } finally {
                ui(() -> invoke(fragment,"dismissNow"));
            }
            awaitUi("calculator after "+name, activity::hasWindowFocus);
        }
    }

    @Override public void onStart() {
        Bundle result=new Bundle();
        try {
            Context context=getTargetContext();
            output=new File(context.getExternalFilesDir(null),"screens");
            output.mkdirs();
            emulator=context.getClassLoader().loadClass("org.emulator.calculator.NativeLib");
            Intent launch=context.getPackageManager().getLaunchIntentForPackage(context.getPackageName());
            launch.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            activity=startActivitySync(launch);
            awaitUi("first calculator window", activity::hasWindowFocus);
            String mode=arguments.getString("mode","boot");
            if (!Boolean.TRUE.equals(core("isDocumentAvailable"))) throw new AssertionError("default: "+core("getKMLLog"));
            if ("boot".equals(mode) || "rotation".equals(mode))
                require("real48gx-adaptive.kml".equals(core("getCurrentKml")),"default HP 48GX");
            if ("boot".equals(mode)) {
                waitForLcd();
                screenshot("first-launch");
                // The first launch already loaded the GX. Exercise each other ROM family once.
                boolean matched=false;
                for (String label : new String[]{"48GX","38G","48SX","50g"}) {
                    String file=label.toLowerCase(java.util.Locale.ROOT);
                    if (arguments.containsKey("models") && !arguments.getString("models").contains("/"+file+"/")) continue;
                    matched=true;
                    boolean gx=file.equals("48gx");
                    if (!gx) {
                        openPicker();
                        select("Adaptive · HP "+label+", Adaptive","real"+file+"-adaptive.kml");
                        waitForLcd();
                        screenshot("HP"+file);
                    }
                    require((boolean)core("supportsSdCard")==file.equals("50g"),"SD availability for "+label);
                    android.util.Log.i("Emu48Check","BOOT " + file + " " + core("getCurrentKml"));
                    if (gx || file.equals("48sx")) arithmetic(file,gx);
                }
                require(matched,"No sampled model in "+arguments.getString("models"));
            } else if ("live".equals(mode)) {
                openPicker();
                waitCount(49);
                shellPackage("pm install -r /data/local/tmp/emu48plus-faces-check.apk");
                waitCount(62);
                ui(() -> { currentPicker().setSelection(48); return null; });
                screenshot("photo-chooser",ui(() -> chooser().getWindow()));
                select("Photo · HP 48GX, Photo","real48gx-xxxl.kml");
                waitForLcd();
                screenshot("photo-48gx");
                openPicker();
                shellPackage("pm uninstall org.emu48.plus.photofaces");
                waitCount(49);
                screenshot("adaptive-chooser-after-removal",ui(() -> chooser().getWindow()));
            } else if ("rotation".equals(mode)) {
                // On a phone the calculator follows the device's orientation; on a large screen
                // (sw600dp, a tablet) it keeps its standard view, portrait for the HP 48
                // (CalculatorOrientation).
                boolean largeScreen = activity.getResources().getConfiguration().smallestScreenWidthDp >= 600;
                int[][] geometry = new int[2][2];
                int[] face = new int[2];
                try {
                    for (int rotation : new int[]{UiAutomation.ROTATION_FREEZE_0, UiAutomation.ROTATION_FREEZE_90}) {
                        require(getUiAutomation().setRotation(rotation),"device rotation");
                        awaitUi("rotation "+rotation, () -> {
                            View decor=activity.getWindow().getDecorView();
                            boolean landscape=activity.getResources().getConfiguration().orientation ==
                                    android.content.res.Configuration.ORIENTATION_LANDSCAPE;
                            return decor.getDisplay().getRotation()==rotation && !decor.isLayoutRequested()
                                    && landscape==(decor.getWidth()>decor.getHeight()) && geometry[landscape?1:0][0]==0;
                        });
                        boolean landscape = activity.getResources().getConfiguration().orientation ==
                                android.content.res.Configuration.ORIENTATION_LANDSCAPE;
                        int index = landscape ? 1 : 0;
                        geometry[index][0] = (int)core("getScreenPositionX");
                        geometry[index][1] = (int)core("getScreenPositionY");
                        face[index] = (int)core("getFaceOrientation");
                        String orientation=landscape ? "landscape" : "portrait";
                        screenshot("48gx-"+orientation);
                        if (android.os.Build.VERSION.SDK_INT>=30) {
                            WindowInsets insets=ui(() -> activity.getWindow().getDecorView().getRootWindowInsets());
                            require(!insets.isVisible(WindowInsets.Type.ime()),"keyboard covering calculator");
                        }
                        checkInsets(orientation);
                    }
                } finally {
                    getUiAutomation().setRotation(UiAutomation.ROTATION_UNFREEZE);
                }
                require(geometry[0][0] > 0 && geometry[1][0] > 0,"LCD geometry in both device orientations");
                if (largeScreen)
                    require(face[0] == face[1] && face[0] != 2 /*SHOWS_LANDSCAPE*/ &&
                            java.util.Arrays.equals(geometry[0], geometry[1]),
                            "large screen: the standard portrait view in both orientations, face "
                                    + face[0] + "/" + face[1]);
                else
                    require(!java.util.Arrays.equals(geometry[0], geometry[1]),"alternate LCD geometry");
            } else {
                throw new AssertionError("unknown mode "+mode+": use boot, live or rotation");
            }
            result.putString("stream","PASS "+mode+" "+core("getCurrentKml")+"\n");
            finish(Activity.RESULT_OK,result);
        } catch (Throwable t) {
            StringWriter trace=new StringWriter();t.printStackTrace(new PrintWriter(trace));
            result.putString("stream","FAIL "+trace);
            finish(Activity.RESULT_CANCELED,result);
        }
    }
}
