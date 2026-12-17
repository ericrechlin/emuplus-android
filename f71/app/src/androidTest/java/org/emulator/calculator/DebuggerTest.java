package org.emulator.calculator;

import androidx.test.core.app.ActivityScenario;
import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;
import org.emulator.seventy.one.MainActivity;
import org.junit.Test;
import org.junit.runner.RunWith;

import java.util.concurrent.atomic.AtomicReference;

import static org.junit.Assert.*;
import static org.junit.Assume.assumeTrue;

@RunWith(AndroidJUnit4.class)
public class DebuggerTest {
    private MainActivity current;

    private void ui(java.util.function.Consumer<MainActivity> action) {
        InstrumentationRegistry.getInstrumentation().runOnMainSync(() -> action.accept(current));
    }

    private int[] waitStoppedRegs() {
        AtomicReference<int[]> ref = new AtomicReference<>();
        ui(a -> {
            assertTrue("Debugger did not stop", DebuggerNative.dbgWaitForStop(3000));
            ref.set(DebuggerNative.dbgGetRegs());
        });
        int[] regs = ref.get();
        assertNotNull("Expected stopped registers", regs);
        return regs;
    }

    @Test
    public void realRomRegistersStepBreakpointAndLifecycle() throws Exception {
        assumeTrue("true".equals(InstrumentationRegistry.getArguments().getString("reviewConfiguredState")));
        try (ActivityScenario<MainActivity> scenario = ActivityScenario.launch(MainActivity.class)) {
            scenario.onActivity(a -> current = a);
            Thread.sleep(2000);
            ui(a -> {
                assertTrue(NativeLib.isDocumentAvailable());
                assertTrue(DebuggerNative.dbgOpen(true));
            });
            try {
                int[] before = waitStoppedRegs();
                Thread.sleep(100);
                int[] stable = waitStoppedRegs();
                assertArrayEquals("Stopped registers must be stable", before, stable);

                String formatted = DebuggerModel.registers(before).text;
                for (String label : new String[]{"A=", "R4=", "D0=", "ST=", "RSTK:"}) {
                    assertTrue(label + " missing: " + formatted, formatted.contains(label));
                }

                AtomicReference<String[]> hpRef = new AtomicReference<>();
                AtomicReference<String[]> clRef = new AtomicReference<>();
                ui(a -> {
                    int pc = before[DebuggerNative.REG_PC];
                    hpRef.set(DebuggerNative.dbgDisassemble(pc, 16, false));
                    clRef.set(DebuggerNative.dbgDisassemble(pc, 16, true));
                });
                assertNotNull(hpRef.get());
                assertNotNull(clRef.get());
                assertEquals(16, hpRef.get().length);

                ui(a -> assertTrue(DebuggerNative.dbgStepInto()));
                int[] after = waitStoppedRegs();
                assertNotEquals("Step must execute an instruction",
                        before[DebuggerNative.REG_CYCLES_LO], after[DebuggerNative.REG_CYCLES_LO]);

                // Find a straight-line instruction and break at its successor
                int target = -1;
                for (int tries = 0; tries < 200 && target < 0; tries++) {
                    final int pc = after[DebuggerNative.REG_PC];
                    AtomicReference<String[]> linesRef = new AtomicReference<>();
                    ui(a -> linesRef.set(DebuggerNative.dbgDisassemble(pc, 2, false)));
                    String[] lines = linesRef.get();
                    if (lines != null && lines.length >= 2) {
                        DebuggerModel.CodeLine cur = DebuggerModel.codeLine(lines[0]);
                        DebuggerModel.CodeLine nxt = DebuggerModel.codeLine(lines[1]);
                        if (cur != null && nxt != null
                                && cur.mnemonic.trim().matches("[ABCDPR][^?]*=.*")
                                && !cur.mnemonic.contains("PC") && !cur.mnemonic.contains("RSTK")) {
                            target = nxt.addr;
                            break;
                        }
                    }
                    ui(a -> assertTrue(DebuggerNative.dbgStepInto()));
                    after = waitStoppedRegs();
                }
                assertTrue("No straight-line instruction found", target >= 0);

                final int bpAddr = target;
                ui(a -> {
                    DebuggerNative.dbgClearBreakpoints();
                    assertTrue(DebuggerNative.dbgAddBreakpoint(DebuggerNative.BP_EXEC, bpAddr) >= 0);
                    assertTrue(DebuggerNative.dbgRun());
                });
                int[] hit = waitStoppedRegs();
                assertEquals(bpAddr, hit[DebuggerNative.REG_PC]);

                // Memory view at PC
                AtomicReference<String> memRef = new AtomicReference<>();
                ui(a -> memRef.set(DebuggerNative.dbgReadMem(bpAddr, 32)));
                assertNotNull(memRef.get());
                assertEquals(32, memRef.get().length());

                ui(a -> {
                    DebuggerNative.dbgClearBreakpoints();
                    assertTrue(DebuggerNative.dbgRun());
                });
                ui(a -> assertTrue(DebuggerNative.dbgBreak()));
                waitStoppedRegs();
            } finally {
                ui(a -> DebuggerNative.dbgClose());
            }

            // Rapid reopen cycles must not consume a stale wakeup
            for (int repeat = 0; repeat < 10; repeat++) {
                ui(a -> {
                    assertTrue(DebuggerNative.dbgOpen(true));
                    DebuggerNative.dbgClose();
                    assertTrue(DebuggerNative.dbgOpen(true));
                });
                waitStoppedRegs();
                ui(a -> DebuggerNative.dbgClose());
            }
        }
    }
}
