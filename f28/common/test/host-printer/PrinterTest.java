package org.emulator.calculator;

class Utils {
    static int getMaximumTextureSize() {
        return 16; // Two lines of paper.
    }
}

public final class PrinterTest {
    private static void paperLimit() {
        PrinterSimulator printer = new PrinterSimulator();
        int[] notifications = { 0 };
        printer.setOnPrinterOutOfPaperListener((line, lines, row, rows) -> {
            assert line == lines && row == rows;
            ++notifications[0];
        });
        printer.write(10);
        printer.write(27);
        printer.write(166);
        for (int i = 0; i < 166; i++) printer.write(0x80);
        assert printer.getImage().lastRow == 15;
        printer.write('A'); // Wraps past the last printable row.
        printer.write('B');
        assert notifications[0] == 1;
        assert printer.getPaperHeight() == printer.getImage().getHeight();
        printer.changePaper();
        assert printer.getPaperHeight() == 1;
        printer.write('A');
        assert printer.getImage().lastRow >= 0;
        assert printer.getPaperHeight() > printer.getImage().lastRow;
    }

    private static void printerModel() {
        PrinterSimulator printer = new PrinterSimulator();
        printer.write(27);
        printer.write(249); // Model B supports ECMA 94.
        printer.write(128);
        printer.setPrinterModel82240A(true);
        printer.write(27);
        printer.write(249); // Model A stays in Roman 8, including text output.
        printer.write(128);
        assert printer.getText().equals("\u2221\u00A0");

        for (boolean modelA : new boolean[] {true, false}) {
            printer.setPrinterModel82240A(modelA);
            printer.changePaper();
            printer.write(27);
            printer.write(254);
            String output = printer.getText();
            assert output.contains("\u00A0"); // Self-test includes the high half.
            assert output.contains((modelA ? "D" : "G") + "\r\n\r\nBAT: 5");
        }
    }

    public static void main(String[] args) {
        paperLimit();
        printerModel();
        System.out.println("printer: all tests passed");
    }
}
