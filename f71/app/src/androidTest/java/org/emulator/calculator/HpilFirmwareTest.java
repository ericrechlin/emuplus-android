package org.emulator.calculator;
import androidx.test.core.app.ActivityScenario;
import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;
import org.emulator.seventy.one.MainActivity;
import org.emulator.seventy.one.PortSettingsFragment;
import org.emulator.seventy.one.R;
import org.junit.Test;
import org.junit.runner.RunWith;
import java.net.*;
import java.io.*;
import java.util.*;
import static org.junit.Assert.*;

/** Real HP-71/82401 ROM controller talking to an independent, deliberately
 * minimal TCP peer (automatic addressing, accessory ID, device ID). The HP-IL ROM is the one of the app.
 * Frame meanings: HP82401A HP-IL IDS; cross-checked against pyILPER pildevbase.py.
 * This is not a printer/storage/PILBox implementation or a full protocol test. */
@RunWith(AndroidJUnit4.class)
public class HpilFirmwareTest {
    private static final class Peer implements AutoCloseable {
        final ServerSocket server=new ServerSocket(0,1,InetAddress.getByName("127.0.0.1"));
        final int incoming;
        final List<Integer> frames=Collections.synchronizedList(new ArrayList<>());
        volatile Socket outbound, returning;
        volatile Throwable failure;
        volatile boolean closed;
        Thread thread;
        int address=-1, next=-1; boolean talker;
        String id="ASTRA71";
        Peer() throws IOException {try(ServerSocket reserve=new ServerSocket(0)){incoming=reserve.getLocalPort();}}
        int respond(int frame) {
            if(frame==0x490){talker=false;next=-1;}
            if(frame==0x49a) address=-1;
            if(frame>=0x580 && frame<0x59f && address<0){address=frame&31;return frame+1;}
            if((frame&0x7e0)==0x440){talker=(frame&31)==address;next=-1;}
            if(frame==0x542) next=-1;
            if(talker && frame==0x562){next=1;return id.charAt(0);}
            if(talker && frame==0x563){next=id.length();return 32;}
            if(talker && frame<0x400 && next>=0){
                if(next<id.length()) return id.charAt(next++);
                next=-1;return 0x540;
            }
            return frame;
        }
        void start() {
            thread=new Thread(() -> {
                try {
                    outbound=server.accept(); // close() unblocks this owned peer on every exit
                    long until=System.currentTimeMillis()+5000;
                    while(returning==null) {
                        try{returning=new Socket(InetAddress.getByName("127.0.0.1"),incoming);}
                        catch(IOException e){if(System.currentTimeMillis()>until)throw e;Thread.sleep(20);}
                    }
                    DataInputStream in=new DataInputStream(outbound.getInputStream());
                    DataOutputStream out=new DataOutputStream(returning.getOutputStream());
                    while(!closed){int frame=in.readUnsignedShort();frames.add(frame);int reply=respond(frame);
                        android.util.Log.i("HpilFirmware",String.format("ROM %03X -> peer %03X",frame,reply));
                        out.writeShort(reply);out.flush();}
                }catch(Throwable e){if(!closed)failure=e;}
            },"HPIL-acceptance-peer");thread.start();
        }
        public void close() throws Exception {
            closed=true;server.close();if(outbound!=null)outbound.close();if(returning!=null)returning.close();
            if(thread!=null){thread.join(2000);assertFalse(thread.isAlive());}
        }
    }
    private void enter(ActivityScenario<MainActivity> scenario,String command) throws Exception {
        SavedState.onMain(a -> { for(char c:(command+"\n").toCharArray()) {
            VirtualKeyMapper.MappedKey k=VirtualKeyMapper.resolve(c);
            assertNotNull(k);assertTrue("firmware command "+command+" key "+(int)c,NativeLib.keyTap(k.vk,k.shift));
        }});
        Thread.sleep(1000);
        SavedState.onMain(a -> android.util.Log.i("HpilFirmware","entered "+command+", the display shows "+SavedState.display(SavedState.save(a))));
    }
    @Test public void realFirmwareResetAndDeviceIdentification() throws Exception {
        org.junit.Assume.assumeTrue("true".equals(InstrumentationRegistry.getArguments().getString("reviewConfiguredState")));
        try(Peer peer=new Peer();ActivityScenario<MainActivity> scenario=ActivityScenario.launch(MainActivity.class)) {
            Thread.sleep(1500);String[] original=new String[3];peer.start();
            SavedState.onMain(a -> {
                original[0]=NativeLib.getCurrentFilename();original[1]=NativeLib.getEmuDirectory();original[2]=NativeLib.getCurrentKml();
                assertEquals(1,NativeLib.onFileNew(original[2],original[1]));
            });
            try {
                Thread.sleep(1000);
                SavedState.onMain(a -> {
                    NativeLib.setConfiguration("settings_hpil_real_devices",1,0,0,null);
                    NativeLib.setConfiguration("settings_hpil_loop_timeout",1,500,0,null);
                    NativeLib.setConfiguration("settings_hpil_connect_timeout",1,1000000,0,null); // us; a busy device takes longer than the usual 10 ms
                    int old=PortSettingsFragment.editPortConfigStart();
                    try {
                        PortSettingsFragment.loadCurrPortConfig();PortSettingsFragment.addNewPort(0,-1);
                        int module=PortSettingsFragment.getPortCfgModuleIndex(0);assertTrue(module>=0);
                        assertTrue(PortSettingsFragment.setPortCfgString(0,module,8,"127.0.0.1"));
                        assertTrue(PortSettingsFragment.setPortCfgInteger(0,module,9,peer.server.getLocalPort()));
                        assertTrue(PortSettingsFragment.setPortCfgInteger(0,module,10,peer.incoming));
                        assertTrue(PortSettingsFragment.applyPort(0,4,"assets/calculators/Hpilrom.bin",0,0,0));
                        PortSettingsFragment.saveCurrPortConfig();
                    } finally {PortSettingsFragment.cleanup();PortSettingsFragment.editPortConfigEnd(old);}
                });
                SavedState.onMain(a -> NativeLib.onViewReset());
                Thread.sleep(2000);
                SavedState.onMain(a -> {NativeLib.keyDown(27);NativeLib.keyUp(27);});
                Thread.sleep(500);
                SavedState.onMain(a -> assertEquals(1,NativeLib.onFileSaveAs(SavedState.newFile(a,"hpil.e71"))));
                enter(scenario,"reset hpil");
                enter(scenario,"control on");
                enter(scenario,"restore io");
                enter(scenario,"disp devid$(1)");
                String result=SavedState.awaitDisplay("ASTRA71",20000);
                SavedState.onMain(a -> {
                    android.util.Log.i("HpilFirmware","DEVID result="+result+" frames="+peer.frames);
                    assertEquals("ASTRA71",result);
                    assertTrue("ROM sent SDI",peer.frames.contains(0x562));
                    assertNull(peer.failure);
                });
            } finally {
                SavedState.onMain(a -> {
                    ((MainScreenView)a.findViewById(R.id.main_screen_view)).releaseHeldInput();
                    SavedState.openAgain(original[0],original[1]);
                    NativeLib.setConfiguration("settings_hpil_real_devices",1,1,0,null);
                    NativeLib.setConfiguration("settings_hpil_connect_timeout",1,10000,0,null);
                });
            }
        }
    }
}
