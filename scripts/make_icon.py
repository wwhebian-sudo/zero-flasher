"""
Generates a polished 128x128 anti-aliased app icon for Zero Flasher:
- Dark midnight-indigo rounded-square tile with amber->cyan electric rim
- Centered crisp microchip silhouette with metallic pins
- Vibrant glowing amber-gold lightning bolt overlaid on the chip
"""
import math
import os
import struct
import sys
import zlib


def clamp(v, lo=0.0, hi=1.0):
    return lo if v < lo else (hi if v > hi else v)


def smoothstep(edge0, edge1, x):
    t = clamp((x - edge0) / (edge1 - edge0))
    return t * t * (3.0 - 2.0 * t)


def mix(a, b, t):
    return a + (b - a) * t


def mix_rgb(c1, c2, t):
    t = clamp(t)
    return (mix(c1[0], c2[0], t), mix(c1[1], c2[1], t), mix(c1[2], c2[2], t))


def over(bg, fg, alpha):
    a = clamp(alpha)
    return (bg[0] * (1 - a) + fg[0] * a, bg[1] * (1 - a) + fg[1] * a, bg[2] * (1 - a) + fg[2] * a)


def sd_rounded_box(px, py, cx, cy, hw, hh, r):
    dx = abs(px - cx) - hw + r
    dy = abs(py - cy) - hh + r
    return math.hypot(max(dx, 0.0), max(dy, 0.0)) + min(max(dx, dy), 0.0) - r


def sd_segment(px, py, ax, ay, bx, by):
    pax, pay = px - ax, py - ay
    bax, bay = bx - ax, by - ay
    h = clamp((pax * bax + pay * bay) / (bax * bax + bay * bay + 1e-12))
    return math.hypot(pax - bax * h, pay - bay * h)


def sd_polygon(px, py, pts):
    min_d = 1e9
    inside = False
    n = len(pts)
    for i in range(n):
        ax, ay = pts[i]
        bx, by = pts[(i + 1) % n]
        d = sd_segment(px, py, ax, ay, bx, by)
        if d < min_d:
            min_d = d
        if (ay > py) != (by > py):
            ix = ax + (bx - ax) * (py - ay) / (by - ay + 1e-12)
            if px < ix:
                inside = not inside
    return -min_d if inside else min_d


def sample_pixel(u, v):
    grad = clamp(u * 0.55 + v * 0.65 - 0.08)
    col = mix_rgb((18, 20, 38), (9, 11, 24), grad)
    tile_d = sd_rounded_box(u, v, 0.5, 0.5, 0.47, 0.47, 0.16)

    # Warm amber glow behind chip
    gd = math.hypot(u - 0.5, v - 0.5)
    col = mix_rgb(col, (245, 158, 11), math.exp(-gd * gd * 8.5) * 0.34)

    # Outer electric rim (amber -> orange -> cyan)
    rim_d = sd_rounded_box(u, v, 0.5, 0.5, 0.445, 0.445, 0.14)
    rim_a = smoothstep(0.011, 0.002, abs(rim_d))
    rim_col = mix_rgb((251, 191, 36), (56, 189, 248), clamp(u * 0.75 + v * 0.55 - 0.15))
    col = over(col, rim_col, rim_a * 0.92)

    # Microchip pins (4 per side)
    pin_col = (148, 163, 184)
    for k in range(4):
        p = 0.35 + k * 0.10
        # Top & bottom pins
        d_t = sd_rounded_box(u, v, p, 0.245, 0.018, 0.055, 0.008)
        d_b = sd_rounded_box(u, v, p, 0.755, 0.018, 0.055, 0.008)
        # Left & right pins
        d_l = sd_rounded_box(u, v, 0.245, p, 0.055, 0.018, 0.008)
        d_r = sd_rounded_box(u, v, 0.755, p, 0.055, 0.018, 0.008)
        d_pin = min(d_t, d_b, d_l, d_r)
        col = over(col, pin_col, smoothstep(0.006, -0.006, d_pin))

    # Chip body shadow
    sh = sd_rounded_box(u, v - 0.02, 0.5, 0.5, 0.225, 0.225, 0.045)
    col = over(col, (2, 4, 12), smoothstep(0.035, -0.01, sh) * 0.55)

    # Chip body
    chip_d = sd_rounded_box(u, v, 0.5, 0.5, 0.22, 0.22, 0.045)
    chip_a = smoothstep(0.006, -0.006, chip_d)
    if chip_a > 0.001:
        c_col = mix_rgb((30, 41, 59), (15, 23, 42), clamp((v - 0.28) / 0.44))
        b_a = smoothstep(0.010, 0.002, abs(chip_d + 0.018))
        c_col = over(c_col, (56, 189, 248), b_a * 0.65)
        col = over(col, c_col, chip_a)

    # Lightning bolt polygon
    bolt = [
        (0.540, 0.305),
        (0.415, 0.525),
        (0.495, 0.525),
        (0.460, 0.695),
        (0.595, 0.470),
        (0.510, 0.470),
    ]
    bd = sd_polygon(u, v, bolt)
    # Soft glow around bolt
    col = over(col, (251, 191, 36), smoothstep(0.055, -0.01, bd) * 0.35)
    ba = smoothstep(0.006, -0.006, bd)
    if ba > 0.001:
        bcol = mix_rgb((254, 240, 138), (245, 158, 11), clamp((v - 0.30) / 0.40))
        col = over(col, bcol, ba)

    mask_a = smoothstep(0.006, -0.006, tile_d)
    final_col = mix_rgb((10, 12, 22), col, mask_a)
    return (
        int(clamp(final_col[0] / 255.0) * 255.0 + 0.5),
        int(clamp(final_col[1] / 255.0) * 255.0 + 0.5),
        int(clamp(final_col[2] / 255.0) * 255.0 + 0.5),
    )


def make_icon(path, size=128, ss=2):
    os.makedirs(os.path.dirname(path) or '.', exist_ok=True)
    rows = []
    inv = 1.0 / (size * ss)
    inv_ss2 = 1.0 / (ss * ss)
    for y in range(size):
        row = bytearray([0])
        for x in range(size):
            ar = ag = ab = 0.0
            for sy in range(ss):
                v = (y * ss + sy + 0.5) * inv
                for sx in range(ss):
                    u = (x * ss + sx + 0.5) * inv
                    r, g, b = sample_pixel(u, v)
                    ar += r; ag += g; ab += b
            row.extend([int(ar * inv_ss2 + 0.5), int(ag * inv_ss2 + 0.5), int(ab * inv_ss2 + 0.5)])
        rows.append(bytes(row))

    def chunk(tag, data):
        return struct.pack('!I', len(data)) + tag + data + struct.pack('!I', zlib.crc32(tag + data) & 0xFFFFFFFF)

    ihdr = struct.pack('!IIBBBBB', size, size, 8, 2, 0, 0, 0)
    png = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', ihdr) + chunk(b'IDAT', zlib.compress(b''.join(rows), 9)) + chunk(b'IEND', b'')
    with open(path, 'wb') as f:
        f.write(png)


if __name__ == '__main__':
    out = sys.argv[1] if len(sys.argv) > 1 else 'assets/images/zero-flasher.png'
    make_icon(out)
    print(f'Generated {out}')
