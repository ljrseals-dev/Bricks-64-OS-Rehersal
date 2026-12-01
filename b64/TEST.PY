import base64, os, random, subprocess, tempfile
EXE = os.path.abspath("./b64host")
d = tempfile.mkdtemp()
os.chdir(d)
def run(args, data):
    i, o = "i", "o"
    open(i, "wb").write(data)
    if os.path.exists(o): os.remove(o)
    r = subprocess.run([EXE] + [a.replace("@I", i).replace("@O", o) for a in args], capture_output=True)
    return r.returncode, (open(o, "rb").read() if os.path.exists(o) else None)
fails = 0
def check(name, ok):
    global fails
    print(("PASS " if ok else "FAIL ") + name); fails += (not ok)
# RFC 4648 vectors
for p, e in [(b"", b""), (b"f", b"Zg=="), (b"fo", b"Zm8="), (b"foo", b"Zm9v"),
             (b"foob", b"Zm9vYg=="), (b"fooba", b"Zm9vYmE="), (b"foobar", b"Zm9vYmFy")]:
    rc, out = run(["E", "@I", "@O", "/W:0"], p)
    exp = e + (b"\r\n" if e else b"")
    check("enc %r" % p, rc == 0 and out == exp)
    rc, out = run(["D", "@I", "@O", "/S"], e)
    check("dec strict %r" % p, rc == 0 and out == p)
# random round trips vs Python, std/urlsafe/wrapped
random.seed(1)
for n in list(range(0, 40)) + [767, 768, 769, 1535, 1536, 5000]:
    data = bytes(random.getrandbits(8) for _ in range(n))
    for url in (0, 1):
        for w in (76, 0, 10):
            args = ["E", "@I", "@O", "/W:%d" % w] + (["/U"] if url else [])
            rc, enc = run(args, data)
            flat = enc.replace(b"\r\n", b"")
            ref = base64.urlsafe_b64encode(data) if url else base64.b64encode(data)
            ok = rc == 0 and flat == ref
            if w and enc: ok = ok and all(len(l) <= w for l in enc.split(b"\r\n"))
            rc2, dec = run(["D", "@I", "@O", "/S"] + (["/U"] if url else []), enc)
            ok = ok and rc2 == 0 and dec == data
            if not ok: check("roundtrip n=%d url=%d w=%d" % (n, url, w), False)
check("random round trips done", fails == 0)
# strict rejections (exit 3) and lenient acceptance
for name, bad in [("bad char", b"Zm9v!mFy"), ("bad len", b"Zm9vY"), ("trailing bits", b"Zm9vYmF="),
                  ("pad mid", b"Zg==Zg=="), ("too much pad", b"Z==="), ("early pad", b"=Zm9")]:
    rc, out = run(["D", "@I", "@O", "/S"], bad)
    check("strict rejects " + name, rc == 3 and out is None)
rc, out = run(["D", "@I", "@O"], b"Zm9v!YmFy\r\n")
check("lenient skips junk", rc == 0 and out == b"foobar")
rc, out = run(["D", "@I", "@O"], b"Zm9vYg")
check("lenient accepts missing pad", rc == 0 and out == b"foob")
rc, _ = run(["X", "@I", "@O"], b"")
check("usage error exit 1", rc == 1)
rc = subprocess.run([EXE, "E", "nonexistent.bin", "o"], capture_output=True).returncode
check("missing input exit 2", rc == 2)
print("ALL PASS" if not fails else "%d FAILED" % fails); raise SystemExit(fails)
