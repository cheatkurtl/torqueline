"""End-to-end test of the launcher with a real package and a local release server.
Usage: python tests/update_e2e.py <torqueline-x.y.z-*.zip|tar.gz>

The "new release" is the same package with its version number patched to 9.9.9."""
import hashlib, http.server, io, os, re, shutil, subprocess, sys, tarfile, tempfile, threading, zipfile

pkg = os.path.abspath(sys.argv[1])
ver = re.search(r"torqueline-(\d+\.\d+\.\d+)-", os.path.basename(pkg)).group(1)
new = "9.9.9"
assert len(ver) == len(new)
win = pkg.endswith(".zip")
exe = ".exe" if win else ""
suffix = os.path.basename(pkg).split(ver, 1)[1]
root = tempfile.mkdtemp(prefix="tl Prüfung ")
web, install, home = (os.path.join(root, d) for d in ("web", "Spiel Ü", "home"))
for d in (web, home):
    os.makedirs(d)


def patch(name, data):
    if os.path.basename(name).startswith("torqueline") and "." not in os.path.basename(name).replace(".exe", ""):
        assert ver.encode() in data, name
        return data.replace(ver.encode(), new.encode())
    return data + b"\nneu\n" if name.endswith("README.md") else data


def rebuild():
    out = io.BytesIO()
    if win:
        with zipfile.ZipFile(pkg) as a, zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as b:
            for i in a.infolist():
                b.writestr(i.filename.replace(ver, new), patch(i.filename, a.read(i)))
    else:
        with tarfile.open(pkg) as a, tarfile.open(fileobj=out, mode="w:gz") as b:
            for i in a.getmembers():
                data = patch(i.name, a.extractfile(i).read()) if i.isfile() else b""
                i.name, i.size = i.name.replace(ver, new), len(data)
                b.addfile(i, io.BytesIO(data))
    return out.getvalue()


def extract():
    shutil.rmtree(install, ignore_errors=True)
    t = os.path.join(root, "x")
    if win:
        zipfile.ZipFile(pkg).extractall(t)
    else:
        tarfile.open(pkg).extractall(t)
    shutil.move(os.path.join(t, os.listdir(t)[0]), install)
    os.makedirs(os.path.join(install, "mods", "meins"))
    open(os.path.join(install, "mods", "meins", "pack.ini"), "w").write("mein")


mode = {"v": "ok"}
name = f"torqueline-{new}{suffix}"
body = rebuild()


class H(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a):
        pass

    def do_GET(self):
        if self.path == "/r/latest/download/SHA256SUMS.txt":
            d = f"{hashlib.sha256(body).hexdigest()}  {name}\n".encode()
        elif self.path == f"/r/download/v{new}/{name}":
            d = body
        else:
            return self.send_error(404)
        if mode["v"] == "404":
            return self.send_error(404)
        cut = d
        if mode["v"] == "cut" and d is body:
            cut = d[: len(d) // 2]
        if mode["v"] == "corrupt" and d is body:
            cut = d[:5000] + bytes([d[5000] ^ 1]) + d[5001:]
        self.send_response(200)
        self.send_header("Content-Length", str(len(d)))
        self.end_headers()
        self.wfile.write(cut)
        self.close_connection = True


srv = http.server.ThreadingHTTPServer(("127.0.0.1", 0), H)
threading.Thread(target=srv.serve_forever, daemon=True).start()
base = f"http://127.0.0.1:{srv.server_port}/r"


def launch(*args, url=base):
    e = dict(os.environ, TORQUELINE_HOME=home, TORQUELINE_UPDATE_URL=url)
    return subprocess.run([os.path.join(install, "torqueline-launcher" + exe), *args], env=e, timeout=120).returncode


def version(what="torqueline"):
    o = subprocess.run([os.path.join(install, what + exe), "--version"], stdout=subprocess.PIPE, timeout=60).stdout
    return o.decode().split()[-1]


def expect(label, want):
    got = version(), version("torqueline-launcher")
    print(f"{'ok  ' if got == (want, want) else 'FAIL'} {label}: {got[0]}")
    assert got == (want, want), label


try:
    extract()
    launch("--update-only", url="http://127.0.0.1:9/r")
    expect("server not reachable", ver)
    for m in ("404", "cut", "corrupt"):
        mode["v"] = m
        launch("--update-only")
        expect(m, ver)
    mode["v"] = "ok"
    launch("--update-only", "--no-update")
    expect("--no-update", ver)
    open(os.path.join(home, "config.ini"), "w").write("[update]\nauto = 0\n")
    launch("--update-only")
    expect("switched off in the options", ver)
    os.remove(os.path.join(home, "config.ini"))
    launch("--update-only")
    expect("update", new)
    assert open(os.path.join(install, "README.md"), "rb").read().endswith(b"neu\n")
    assert open(os.path.join(install, "mods", "meins", "pack.ini")).read() == "mein", "player's mod"
    assert os.path.exists(os.path.join(install, ".update", "old", "torqueline" + exe)), "backup"
    assert not os.path.exists(os.path.join(install, ".update", "journal"))
    launch("--update-only")
    expect("nothing newer", new)
    print("all good")
finally:
    srv.shutdown()
    shutil.rmtree(root, ignore_errors=True)
