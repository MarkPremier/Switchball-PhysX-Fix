"""python test/crop.py out.png scale x y w h a.png b.png ... : the same cut from several of our own 8-bit RGB pictures, side by side and enlarged"""
import sys, zlib, struct, numpy as np
def rd(f):
    b = open(f, "rb").read(); w, h = struct.unpack(">II", b[16:24]); i = 8; z = b""
    while i < len(b): n = struct.unpack(">I", b[i:i+4])[0]; z += b[i+8:i+8+n] if b[i+4:i+8] == b"IDAT" else b""; i += 12 + n
    return np.frombuffer(zlib.decompress(z), np.uint8).reshape(h, 1 + 3 * w)[:, 1:].reshape(h, w, 3)
o, s, x, y, w, h = sys.argv[1], *map(int, sys.argv[2:7]); im = np.concatenate([np.repeat(np.repeat(rd(f)[y:y+h, x:x+w], s, 0), s, 1) for f in sys.argv[7:]], 1); H, W = im.shape[:2]
c = lambda t, z: struct.pack(">I", len(z)) + t + z + struct.pack(">I", zlib.crc32(t + z)); open(o, "wb").write(b"\x89PNG\r\n\x1a\n" + c(b"IHDR", struct.pack(">IIBBBBB", W, H, 8, 2, 0, 0, 0)) + c(b"IDAT", zlib.compress(b"".join(b"\0" + q.tobytes() for q in im))) + c(b"IEND", b""))
