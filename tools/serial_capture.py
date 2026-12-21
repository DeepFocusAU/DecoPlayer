# Reset the board, optionally send keys, and print serial output.
# usage: python serial_capture.py PORT SECONDS [KEYS]
#   KEYS are sent 0.6 s apart after a 5 s boot wait ('m' = MOVE, 's' = SELECT)
import serial, sys, time

port, seconds = sys.argv[1], float(sys.argv[2])
keys = sys.argv[3] if len(sys.argv) > 3 else ""
s = serial.Serial(port, 115200, timeout=0.2)
s.dtr = False; s.rts = True; time.sleep(0.1); s.rts = False   # pulse EN = reset

def pump(t):
    end = time.time() + t
    while time.time() < end:
        d = s.read(4096)
        if d: sys.stdout.write(d.decode("utf-8", "replace")); sys.stdout.flush()

if keys:
    pump(5)
    for k in keys:
        s.write(k.encode()); print(f"\n>> sent '{k}'"); pump(0.6)
pump(seconds)
s.close()
