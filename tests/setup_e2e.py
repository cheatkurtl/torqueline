"""End-to-end test of the Windows installer.
Usage: python tests/setup_e2e.py <torqueline-x.y.z-windows-x64-setup.exe> [--game]

Shortcuts and the registry entry go to test places. --game also plays the whole update story with the real game
(needs a graphics card): the installed game finds version 9.9.9, installs it and comes back as 9.9.9."""
import hashlib, http.server, io, os, re, shutil, subprocess, sys, tempfile, threading, time, winreg, zipfile

setup = os.path.abspath(sys.argv[1])
ver = re.search(r"torqueline-(\d+\.\d+\.\d+)-", os.path.basename(setup)).group(1)
new = "9.9.9"
root = tempfile.mkdtemp(prefix="tl Setup Ü ")
d = os.path.join(root, "Programme", "Torqueline")
home = os.path.join(root, "home")
os.makedirs(home)
KEY = r"Software\Microsoft\Windows\CurrentVersion\Uninstall\Torqueline-Test"
env = dict(os.environ, TORQUELINE_SETUP_TEST=root, TORQUELINE_HOME=home)
links = [os.path.join(root, w, "Torqueline.lnk") for w in ("menu", "desktop")]


def run(exe, *a):
    return subprocess.run([exe, *a], env=env, timeout=120, cwd=root).returncode


def check(label, ok):
    print("ok  " if ok else "FAIL", label, flush=True)
    assert ok, label


def j(*p):
    return os.path.join(d, *p)


def version(n="torqueline"):
    return subprocess.run([j(n + ".exe"), "--version"], stdout=subprocess.PIPE, timeout=60).stdout.decode().split()[-1]


def reg(name):
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, KEY) as k:
            return winreg.QueryValueEx(k, name)[0]
    except OSError:
        return None


def update_story():
    raw = open(setup, "rb").read()
    n = int.from_bytes(raw[-16:-8], "little")
    out = io.BytesIO()
    with zipfile.ZipFile(io.BytesIO(raw[-16 - n : -16])) as a, zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as b:
        for i in a.infolist():
            x = a.read(i)
            if i.filename.endswith(".exe"):
                x = x.replace(ver.encode(), new.encode())
            b.writestr(i.filename.replace(ver, new), x)
    pkg, name = out.getvalue(), f"torqueline-{new}-windows-x64.zip"

    class H(http.server.BaseHTTPRequestHandler):
        def log_message(self, *a):
            pass

        def do_GET(self):
            r = f"{hashlib.sha256(pkg).hexdigest()}  {name}\n".encode() if self.path.endswith("SHA256SUMS.txt") else pkg
            self.send_response(200)
            self.send_header("Content-Length", str(len(r)))
            self.end_headers()
            self.wfile.write(r)

    srv = http.server.ThreadingHTTPServer(("127.0.0.1", 0), H)
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    e = dict(env, TORQUELINE_UPDATE_URL=f"http://127.0.0.1:{srv.server_port}/r")
    log = os.path.join(home, "torqueline.log")
    t = time.time()
    rc = subprocess.run([j("torqueline.exe"), "--accept-update", "--hidden", "--mute", "--quality", "0"], env=e, timeout=90).returncode
    check(f"game asked and closed itself ({time.time() - t:.0f} s)", rc == 0)
    seen = ""
    while time.time() - t < 100 and f"Torqueline {new}" not in seen:
        time.sleep(0.5)
        seen = open(log, encoding="utf-8", errors="replace").read() if os.path.exists(log) else ""
    check(f"new version is running ({time.time() - t:.0f} s)", f"Torqueline {new}" in seen)
    time.sleep(2)
    check("uninstaller refuses while the game runs", run(j("uninstall.exe"), "/S") == 1 and os.path.exists(j("torqueline.exe")))
    want = j("torqueline.exe").replace("'", "''")
    subprocess.run(["powershell", "-NoProfile", "-Command", f"Get-Process torqueline | Where-Object Path -eq '{want}' | Stop-Process -Force"])
    time.sleep(1)
    check("both programs are new", (version(), version("torqueline-launcher")) == (new, new))
    srv.shutdown()


try:
    check("install", run(setup, "/S", "/D=" + d) == 0)
    check("version", version() == ver and version("torqueline-launcher") == ver)
    check("shortcuts", all(map(os.path.exists, links)))
    check("entry under apps", reg("DisplayVersion") == ver and reg("InstallLocation") == d and os.path.exists(j("uninstall.exe")))
    check("nothing left over", not os.path.exists(j(".setup")))
    os.makedirs(j("mods", "meins"))
    for p in (j("mods", "meins", "pack.ini"), j("mods", "beispiel-pack", "eigenes.txt"), j("data", "alt.txt")):
        open(p, "w").write("mein")
    check("install over it", run(setup, "/S", "/D=" + d) == 0 and version() == ver)
    check("own mods stay, old data goes", os.path.exists(j("mods", "meins", "pack.ini")) and os.path.exists(j("mods", "beispiel-pack", "eigenes.txt")) and not os.path.exists(j("data", "alt.txt")))
    other = os.path.join(root, "Fotos")
    os.makedirs(other)
    open(os.path.join(other, "bild.txt"), "w").write("x")
    check("refuses a folder with other files", run(setup, "/S", "/D=" + other) == 1 and os.listdir(other) == ["bild.txt"])
    broken = os.path.join(root, "kaputt-setup.exe")
    b = bytearray(open(setup, "rb").read())
    b[len(b) // 2] ^= 255
    open(broken, "wb").write(b)
    check("damaged installer changes nothing", run(broken, "/S", "/D=" + os.path.join(root, "neu")) == 1 and not os.path.exists(os.path.join(root, "neu")))
    if "--game" in sys.argv:
        update_story()
    check("uninstall", run(j("uninstall.exe"), "/S") == 0)
    left = sorted(os.path.relpath(os.path.join(r, x), d).replace("\\", "/") for r, _, q in os.walk(d) for x in q)
    check("only the player's own files are left", left == ["mods/beispiel-pack/eigenes.txt", "mods/meins/pack.ini"])
    check("shortcuts and entry gone", not any(map(os.path.exists, links)) and reg("DisplayVersion") is None)
    print("all good")
finally:
    try:
        winreg.DeleteKey(winreg.HKEY_CURRENT_USER, KEY)
    except OSError:
        pass
    shutil.rmtree(root, ignore_errors=True)
