"""python test/music.py : are HD's level tracks the same recordings as the 2007 ones? Decodes both to 4 kHz mono and lines them up."""
import sys, struct, subprocess, os, tempfile, time, threading, shutil, numpy as np
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path; from concurrent.futures import ThreadPoolExecutor
R = Path(__file__).resolve().parent.parent; sys.path.insert(0, str(R)); import swport
T = {"sky": "skyworld/sound/skyworld", "ice": "iceworld/sound/music_iceworld", "cave": "caveworld/sound/music_caveworld", "cloud": "cloudworld/sound/music_cloudworld", "lava": "lavaworld/sound/Lava_beta_pc"}; F = 4000
def old(k):
    o = R / f"test/out/music_{k}.npy"
    b = swport.unpack((R / f"original2007/packed/resource/{T[k]}.ogg").read_bytes()); rate = struct.unpack_from("<I", b, 40)[0]; n = struct.unpack_from("<q", b, b.rfind(b"OggS") + 6)[0]
    if o.exists(): return np.load(o), b[39], rate, n / rate
    e = next(p for p in (Path(os.environ.get(v, "")) / "Microsoft/Edge/Application/msedge.exe" for v in ("ProgramFiles(x86)", "ProgramFiles")) if p.exists())
    got = {}
    class H(BaseHTTPRequestHandler):                # only this PC can reach it
        def log_message(self, *a): pass
        def do_GET(self):
            d = b if self.path == "/o" else ("""<script>(async()=>{let o;try{const b=await(await fetch("/o")).arrayBuffer();const a=await new OfflineAudioContext(1,1,%d).decodeAudioData(b);const C=a.numberOfChannels;o=new Float32Array(a.length);for(let c=0;c<C;c++){const d=a.getChannelData(c);for(let i=0;i<o.length;i++)o[i]+=d[i]/C}}catch(e){o="failed "+e}fetch("/r",{method:"POST",body:o})})()</script>""" % F).encode()
            self.send_response(200); self.send_header("Content-Type", "text/html"); self.send_header("Content-Length", str(len(d))); self.end_headers(); self.wfile.write(d)
        def do_POST(self): got["x"] = self.rfile.read(int(self.headers["Content-Length"])); self.send_response(200); self.send_header("Content-Length", "0"); self.end_headers()
    w = ThreadingHTTPServer(("127.0.0.1", 0), H); threading.Thread(target=w.serve_forever, daemon=True).start()
    t = tempfile.mkdtemp(); pr = subprocess.Popen([str(e), "--headless=new", "--disable-gpu", "--no-first-run", f"--user-data-dir={t}\\p", "--remote-debugging-port=0", f"http://127.0.0.1:{w.server_port}/"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for _ in range(600):
        if "x" in got: break
        time.sleep(0.1)
    subprocess.run(["taskkill", "/T", "/F", "/PID", str(pr.pid)], capture_output=True); w.shutdown(); shutil.rmtree(t, ignore_errors=True); x = got.get("x", b"no answer")
    if len(x) < 200: print(k, x); return None, b[39], rate, n / rate
    a = np.frombuffer(x, "<f4").copy(); np.save(o, a); return a, b[39], rate, n / rate
A1 = [256, 512, 0, 192, 240, 460, 392]; A2 = [0, -256, 0, 64, 0, -208, -232]; AD = np.array([230, 230, 230, 230, 307, 409, 512, 614, 768, 614, 512, 409, 307, 230, 230, 230])
def adpcm(b, ba):                                 # Microsoft ADPCM, stereo, all blocks at once -> mono
    n = len(b) // ba; q = np.frombuffer(b, np.uint8, n * ba).reshape(n, ba); s = lambda k: q[:, k:k + 4].copy().view("<i2").astype(np.int64); pr = np.minimum(q[:, :2], 6); c1 = np.array(A1)[pr]; c2 = np.array(A2)[pr]; d, s1, s2 = s(2), s(6), s(10); out = [s2.mean(1), s1.mean(1)]
    for k in range(14, ba):
        nb = np.stack([q[:, k] >> 4, q[:, k] & 15], 1).astype(np.int64); g = np.where(nb > 7, nb - 16, nb); v = np.clip((s1 * c1 + s2 * c2) // 256 + g * d, -32768, 32767); s2, s1 = s1, v; d = np.maximum(d * AD[nb] // 256, 16); out.append(v.mean(1))
    return np.stack(out, 1).reshape(-1)
def slow(x, r):                                   # band-limit, then 4 kHz
    n = len(x); X = np.fft.rfft(x); m = int(n * F / r); return np.fft.irfft(X[:m // 2 + 1], m).astype("f4") * m / n
def bank():
    p = Path(os.environ.get("SB_HD", "P:/SteamLibrary/steamapps/common/Switchball")) / "data/bod/common/audio/xact/wavebank_music.xwb"; b = p.read_bytes(); o = struct.unpack_from("<I", b, 20)[0]; d = struct.unpack_from("<I", b, 44)[0]
    for i in range(6): f, fm, po, pl = struct.unpack_from("<4I", b, o + 24 * i); yield i, slow(adpcm(b[d + po:d + po + pl], ((fm >> 23 & 255) + 22) * 2), fm >> 5 & 0x3ffff)
def match(a, b):
    n = 1 << int(np.ceil(np.log2(len(a) + len(b)))); c = np.fft.irfft(np.fft.rfft(a, n) * np.conj(np.fft.rfft(b, n)), n); k = int(np.argmax(np.abs(c))); k = k - n if k >= len(a) else k
    x, y = (a[k:], b) if k >= 0 else (a, b[-k:]); m = min(len(x), len(y)); x, y = x[:m], y[:m]; return float(x @ y / np.sqrt((x @ x) * (y @ y) + 1e-9)), k / F, m / F, float(np.sqrt((y @ y) / (x @ x)))
if __name__ == "__main__":
    with ThreadPoolExecutor(3) as ex: O = dict(zip(T, ex.map(old, T)))
    H = list(bank())
    for k, (a, ch, rate, sec) in O.items():
        if a is None: print(k, "2007 track did not decode"); continue
        r = sorted(((match(a, h), i, len(h) / F) for i, h in H), key=lambda z: -abs(z[0][0])); (c, off, ov, gain), i, hs = r[0]
        print(f"{k}: 2007 {sec:.1f} s {ch} ch {rate} Hz | best HD bank entry {i} ({hs:.1f} s) match {c:.3f}, shift {off:.2f} s, over {ov:.1f} s, HD level x{gain:.2f} | next best {abs(r[1][0][0]):.3f}")
