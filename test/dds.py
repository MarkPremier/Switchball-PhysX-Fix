"""python test/dds.py <out.png> <2007 texture name>...: shows packed 2007 textures side by side (colour above, alpha below)"""
import sys, struct, zlib, numpy as np; from pathlib import Path
R = Path(__file__).resolve().parent.parent; sys.path.insert(0, str(R)); import swport
def png(p, a): h, w = a.shape[:2]; raw = b"".join(b"\0" + a[y].tobytes() for y in range(h)); c = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d)); Path(p).write_bytes(b"\x89PNG\r\n\x1a\n" + c(b"IHDR", struct.pack(">2I5B", w, h, 8, 2, 0, 0, 0)) + c(b"IDAT", zlib.compress(raw)) + c(b"IEND", b""))
def load(n):
    b = swport.unpack((R / f"original2007/packed/resource/common/graphic/texture/{n}.dds").read_bytes()); h, w = struct.unpack_from("<2I", b, 12); fl, four, bits = struct.unpack_from("<I4sI", b, 80); cube = struct.unpack_from("<I", b, 112)[0]; print(n, w, h, four, bits, "cube" if cube & 0x200 else "", len(b))
    if four[:3] != b"DXT": k = bits // 8; a = np.frombuffer(b, np.uint8, w * h * k, 128).reshape(h, w, k); o = np.full((h, w, 4), 255, np.uint8); o[..., :3] = a[..., 2::-1] if k >= 3 else a[..., :1]; o[..., 3] = a[..., 3] if k == 4 else 255; return o
    bs = 8 if four == b"DXT1" else 16; o = np.zeros((h, w, 4), np.uint8); p = 128
    for y in range(0, h, 4):
        for x in range(0, w, 4):
            q = b[p:p + bs]; p += bs; c0, c1, ix = struct.unpack("<HHI", q[-8:]); e = lambda c: np.array([(c >> 11) * 255 / 31, (c >> 5 & 63) * 255 / 63, (c & 31) * 255 / 31]); A, B = e(c0), e(c1); al = [255] * 16
            C = [A, B, (2 * A + B) / 3, (A + 2 * B) / 3] if bs == 16 or c0 > c1 else [A, B, (A + B) / 2, A * 0]
            if four == b"DXT3": v = int.from_bytes(q[:8], "little"); al = [(v >> 4 * i & 15) * 17 for i in range(16)]
            if four == b"DXT5": a0, a1 = q[0], q[1]; v = int.from_bytes(q[2:8], "little"); T = [a0, a1] + ([((7 - i) * a0 + i * a1) / 7 for i in range(1, 7)] if a0 > a1 else [((5 - i) * a0 + i * a1) / 5 for i in range(1, 5)] + [0, 255]); al = [T[v >> 3 * i & 7] for i in range(16)]
            for i in range(16):
                if y + i // 4 < h and x + i % 4 < w: o[y + i // 4, x + i % 4] = [*C[ix >> 2 * i & 3], al[i]]
    return o
if __name__ == "__main__":
    S = 170; sh = np.full((2 * S + 6, (S + 6) * (len(sys.argv) - 2), 3), 60, np.uint8)
    for i, n in enumerate(sys.argv[2:]):
        a = load(n); h, w = a.shape[:2]; a = a[np.arange(S) * h // S][:, np.arange(S) * w // S]; x = i * (S + 6); sh[:S, x:x + S] = a[..., :3]; sh[S + 6:, x:x + S] = a[..., 3:]; print("  mean colour", a[..., :3].reshape(-1, 3).mean(0).round(), "alpha", a[..., 3].mean().round())
    png(sys.argv[1], sh)
