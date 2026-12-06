# Draws the app icon procedurally (stdlib only): rounded square with a
# gradient, a white handheld silhouette and a sync arrow. Writes PNG, ICO and ICNS.
# Usage: python tools/make_icon.py src/resources/icons
import math, struct, sys, zlib, os

def render(size, ss=4):
    n = size * ss
    px = [[(0, 0, 0, 0)] * n for _ in range(n)]
    def inside_round_rect(x, y, x0, y0, x1, y1, r):
        if x < x0 or x > x1 or y < y0 or y > y1: return False
        cx = min(max(x, x0 + r), x1 - r); cy = min(max(y, y0 + r), y1 - r)
        return (x - cx) ** 2 + (y - cy) ** 2 <= r * r
    top = (0x5b, 0x4b, 0xdb); bot = (0x2a, 0x9d, 0xd8)
    for j in range(n):
        for i in range(n):
            u, v = (i + .5) / n, (j + .5) / n
            if not inside_round_rect(u, v, .03, .03, .97, .97, .2):
                continue
            t = (u + v) / 2
            col = tuple(int(top[k] * (1 - t) + bot[k] * t) for k in range(3))
            a = 255
            # handheld body
            if inside_round_rect(u, v, .14, .30, .86, .74, .10):
                col = (255, 255, 255)
                # screen
                if inside_round_rect(u, v, .33, .36, .67, .64, .03):
                    col = tuple(int(c * .85) for c in (top if v < .5 else bot))
                # d-pad
                if (abs(u - .225) < .025 and abs(v - .52) < .07) or (abs(u - .225) < .07 and abs(v - .52) < .025):
                    col = (60, 60, 80)
                # buttons
                for bx, by in ((.76, .47), (.80, .55), (.72, .55), (.76, .62)):
                    if (u - bx) ** 2 + (v - by) ** 2 < .022 ** 2:
                        col = (60, 60, 80)
            # down arrow above the device (push to device)
            if abs(u - .5) < .045 and .08 < v < .20:
                col = (255, 255, 255)
            if .18 <= v < .27 and abs(u - .5) < (.27 - v) * 1.2:
                col = (255, 255, 255)
            px[j][i] = col + (a,)
    out = []
    for y in range(size):
        row = []
        for x in range(size):
            r = g = b = a = 0
            for dy in range(ss):
                for dx in range(ss):
                    p = px[y * ss + dy][x * ss + dx]
                    r += p[0] * p[3]; g += p[1] * p[3]; b += p[2] * p[3]; a += p[3]
            if a:
                row.append((r // a, g // a, b // a, a // (ss * ss)))
            else:
                row.append((0, 0, 0, 0))
        out.append(row)
    return out

def png(img):
    h = len(img); w = len(img[0])
    raw = b''.join(b'\x00' + bytes(c for p in row for c in p) for row in img)
    def chunk(t, d): return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    return b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b'')

out = sys.argv[1]
sizes = [16, 24, 32, 48, 64, 128, 256]
pngs = {s: png(render(s, 4 if s <= 64 else 2)) for s in sizes + [512]}
open(os.path.join(out, 'app.png'), 'wb').write(pngs[256])
hdr = struct.pack('<HHH', 0, 1, len(sizes)); off = 6 + 16 * len(sizes); dirs = b''; data = b''
for s in sizes:
    d = pngs[s]
    dirs += struct.pack('<BBBBHHII', s % 256, s % 256, 0, 0, 1, 32, len(d), off + len(data)); data += d
open(os.path.join(out, 'app.ico'), 'wb').write(hdr + dirs + data)
# macOS: ICNS with PNG payloads (retina variants reuse the larger renders).
icns_types = [(b'ic11', 32), (b'ic12', 64), (b'ic07', 128), (b'ic08', 256), (b'ic13', 256), (b'ic09', 512), (b'ic14', 512)]
body = b''.join(t + struct.pack('>I', 8 + len(pngs[s])) + pngs[s] for t, s in icns_types)
open(os.path.join(out, 'app.icns'), 'wb').write(b'icns' + struct.pack('>I', 8 + len(body)) + body)
print('ok')
