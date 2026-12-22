"""Set ESP32 system time from the host, then display its serial output."""
import time
import serial

with serial.Serial('COM6', 115200, timeout=1) as port:
    time.sleep(3)
    port.write(f'T{int(time.time())}\n'.encode())
    port.flush()
    end = time.monotonic() + 180
    while time.monotonic() < end:
        line = port.readline()
        if line:
            print(line.decode(errors='replace').rstrip(), flush=True)
