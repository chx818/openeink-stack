import sys
import time
import serial

with serial.Serial('COM6', 115200, timeout=1) as port:
    print('SERIAL OPEN', flush=True)
    time.sleep(3)
    port.write(b't')
    port.flush()
    deadline = time.monotonic() + 120
    while time.monotonic() < deadline:
        line = port.readline()
        if line:
            text = line.decode(errors='replace').rstrip()
            print(text, flush=True)
            if 'TEST ENDED' in text:
                break
