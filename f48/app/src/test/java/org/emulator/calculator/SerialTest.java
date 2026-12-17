package org.emulator.calculator;

import java.io.IOException;
import java.lang.reflect.Proxy;
import java.util.List;

import org.emulator.calculator.usbserial.driver.SerialTimeoutException;
import org.emulator.calculator.usbserial.driver.UsbSerialPort;
import org.junit.Test;
import static org.junit.Assert.*;

public class SerialTest {
    private static UsbSerialPort port(Integer timeoutAfter) {
        return (UsbSerialPort) Proxy.newProxyInstance(UsbSerialPort.class.getClassLoader(),
                new Class<?>[]{UsbSerialPort.class}, (port, method, args) -> {
                    assertEquals("write", method.getName());
                    if (timeoutAfter == null) return null;
                    SerialTimeoutException timeout = new SerialTimeoutException("timeout");
                    timeout.bytesTransferred = timeoutAfter;
                    throw timeout;
                });
    }

    @Test public void unavailablePortsAreRejectedBeforeLookup() {
        var ports = List.of(port(null), port(null));
        assertSame(ports.get(0), Serial.portAt(ports, 0));
        assertSame(ports.get(1), Serial.portAt(ports, 1));
        assertNull(Serial.portAt(ports, ports.size()));
        assertNull(Serial.portAt(ports, -1));
    }

    @Test public void writeReportsOnlyBytesActuallySent() throws IOException {
        byte[] data = new byte[5];
        assertEquals(data.length, Serial.writeToPort(port(null), data));
        assertEquals(0, Serial.writeToPort(port(0), data));
        assertEquals(2, Serial.writeToPort(port(2), data));
    }
}
