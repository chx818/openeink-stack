"""Observe the gateway without toggling its reset/boot lines or setting time."""
import time
import serial

port = serial.Serial()
port.port = 'COM6'
port.baudrate = 115200
port.timeout = 1
port.dtr = False
port.rts = False
port.open()
print('OBSERVING', flush=True)
try:
    end = time.monotonic() + 65
    while time.monotonic() < end:
        line = port.readline()
        if line:
            print(line.decode(errors='replace').rstrip(), flush=True)
finally:
    port.close()
