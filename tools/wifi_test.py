# End-to-end WiFi transfer test: resets the player, opens Settings > WiFi file
# transfer via serial key presses, then lists, uploads and deletes a file over HTTP.
# usage: python wifi_test.py PORT FILE_TO_UPLOAD
import json, os, re, sys, time, uuid, urllib.parse, urllib.request
import serial

port, upload_path = sys.argv[1], sys.argv[2]
s = serial.Serial(port, 115200, timeout=0.1)
s.dtr = False; s.rts = True; time.sleep(0.1); s.rts = False

def read_until(pattern, timeout):
    buf, end = "", time.time() + timeout
    while time.time() < end:
        d = s.read(4096).decode("utf-8", "replace")
        if d:
            buf += d
            for line in d.splitlines():
                if line.startswith(("WiFi", "SD ", "Library: 7", "Library: 8")) or "E]" in line:
                    print("  serial:", line.strip())
            m = re.search(pattern, buf)
            if m: return m
    return None

read_until(r"Library: \d+ tracks", 15)
time.sleep(2)
# Now Playing highlight starts on PLAY: 4x MOVE -> Settings icon, SELECT,
# MOVE -> "WiFi file transfer", SELECT
for k in "mmmmsms":
    s.write(k.encode()); time.sleep(0.5)
m = read_until(r"WiFi transfer ready: (http://[\d.]+)", 30)
if not m: sys.exit("FAIL: player never reported WiFi transfer ready")
base = m.group(1)
print("Player URL:", base)

def get(path):
    t = time.time(); r = urllib.request.urlopen(base + path, timeout=20)
    return r.status, r.read(), time.time() - t

st, body, dt = get("/")
print(f"GET /            {st}  {len(body)} bytes  {dt:.2f}s")
st, body, dt = get("/api/files")
d = json.loads(body)
print(f"GET /api/files   {st}  {len(d['files'])} files, {d['used']/1e6:.0f} MB used of {d['total']/1e9:.1f} GB  {dt:.2f}s")

name = "zz-upload-test.mp3"
data = open(upload_path, "rb").read()
boundary = uuid.uuid4().hex
body = (f"--{boundary}\r\nContent-Disposition: form-data; name=\"file\"; filename=\"{name}\"\r\n"
        f"Content-Type: audio/mpeg\r\n\r\n").encode() + data + f"\r\n--{boundary}--\r\n".encode()
req = urllib.request.Request(base + "/api/upload", data=body, method="POST",
                             headers={"Content-Type": f"multipart/form-data; boundary={boundary}"})
t = time.time(); r = urllib.request.urlopen(req, timeout=120); dt = time.time() - t
print(f"POST /api/upload {r.status}  {r.read().decode()}  {len(data)/1e6:.2f} MB in {dt:.1f}s = {len(data)/1024/dt:.0f} KB/s")

st, body, _ = get("/api/files")
f = [x for x in json.loads(body)["files"] if x["name"] == name]
print("Uploaded file on card:", f[0] if f else "MISSING", "| size matches:", bool(f) and f[0]["size"] == len(data))

req = urllib.request.Request(base + "/api/delete", data=urllib.parse.urlencode({"name": name}).encode(), method="POST")
r = urllib.request.urlopen(req, timeout=20)
print(f"POST /api/delete {r.status}  {r.read().decode()}")
st, body, _ = get("/api/files")
print("Still on card after delete:", any(x["name"] == name for x in json.loads(body)["files"]))

try:
    req = urllib.request.Request(base + "/api/delete", data=b"name=../secret", method="POST")
    urllib.request.urlopen(req, timeout=10); print("Path check: FAIL (accepted)")
except urllib.error.HTTPError as e:
    print(f"Path check: rejected with {e.code} (good)")
s.close()
