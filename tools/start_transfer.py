# Reset the player, open Settings > WiFi file transfer via serial key presses,
# then keep printing serial output (useful while testing OTA uploads).
# usage: python start_transfer.py PORT SECONDS
import re, sys, time
import serial

port, seconds = sys.argv[1], float(sys.argv[2])
s = serial.Serial(port, 115200, timeout=0.1)
s.dtr = False; s.rts = True; time.sleep(0.1); s.rts = False
end, sent, buf = time.time() + seconds, False, ""
boot = time.time()
while time.time() < end:
    d = s.read(4096).decode("utf-8", "replace")
    if d:
        buf += d
        for line in d.splitlines():
            if not line.startswith("Player:"):
                print(line, flush=True)
    if not sent and re.search(r"Library: (\d+ tracks|cannot open root)", buf) and time.time() - boot > 6:
        for k in "mmmmsms":   # 4x MOVE to Settings, SELECT, MOVE, SELECT
            s.write(k.encode()); time.sleep(0.5)
        sent = True
s.close()
