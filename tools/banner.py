# Banner 256x128 del menu HOME: foto del sito + scritta FANTA VINCENZO (font 5x7).
import struct, sys, zlib

def read_png_rgb(path):
    d = open(path, 'rb').read()
    w, h = struct.unpack('>II', d[16:24])
    pos, idat = 8, b''
    while pos < len(d):
        n, = struct.unpack('>I', d[pos:pos+4]); t = d[pos+4:pos+8]
        if t == b'IDAT': idat += d[pos+8:pos+8+n]
        pos += 12 + n
    raw = zlib.decompress(idat); bpp = 3; stride = w * bpp
    rows, prev, i = [], bytearray(stride), 0
    for _ in range(h):
        f = raw[i]; line = bytearray(raw[i+1:i+1+stride]); i += 1 + stride
        for x in range(stride):
            a = line[x-bpp] if x >= bpp else 0; b = prev[x]; c = prev[x-bpp] if x >= bpp else 0
            if f == 1: line[x] = (line[x] + a) & 255
            elif f == 2: line[x] = (line[x] + b) & 255
            elif f == 3: line[x] = (line[x] + (a + b) // 2) & 255
            elif f == 4:
                p = a + b - c; pa, pb, pc = abs(p-a), abs(p-b), abs(p-c)
                line[x] = (line[x] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        rows.append(line); prev = line
    return w, h, rows

def write_png(path, w, h, px):
    raw = b''.join(b'\x00' + bytes(v for p in px[y*w:(y+1)*w] for v in p) for y in range(h))
    chunk = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    open(path, 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0))
                           + chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b''))

FONT = {
 'F': ["11111","10000","10000","11110","10000","10000","10000"],
 'A': ["01110","10001","10001","11111","10001","10001","10001"],
 'N': ["10001","11001","10101","10011","10001","10001","10001"],
 'T': ["11111","00100","00100","00100","00100","00100","00100"],
 'V': ["10001","10001","10001","10001","10001","01010","00100"],
 'I': ["11111","00100","00100","00100","00100","00100","11111"],
 'C': ["01111","10000","10000","10000","10000","10000","01111"],
 'E': ["11111","10000","10000","11110","10000","10000","11111"],
 'Z': ["11111","00001","00010","00100","01000","10000","11111"],
 'O': ["01110","10001","10001","10001","10001","10001","01110"],
}

W, H = 256, 128
lerp = lambda a, b, t: tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(3))
px = [lerp((0x3a, 0x26, 0x15), (0x14, 0x0c, 0x07), y / (H - 1)) for y in range(H) for _ in range(W)]
def put(x, y, c):
    if 0 <= x < W and 0 <= y < H: px[y * W + x] = c
def rect(x, y, w, h, c):
    for j in range(h):
        for i in range(w): put(x + i, y + j, c)

GOLD, ORANGE = (0xf2, 0xc1, 0x4e), (0xe8, 0x76, 0x2c)
sw, sh, src = read_png_rgb(sys.argv[1])
S, X0, Y0 = 88, 10, (H - 88) // 2
rect(X0 - 2, Y0 - 2, S + 4, S + 4, GOLD)
for y in range(S):
    for x in range(S):  # media dei pixel sorgente coperti
        x0, x1 = x * sw // S, max(x * sw // S + 1, (x + 1) * sw // S)
        y0, y1 = y * sh // S, max(y * sh // S + 1, (y + 1) * sh // S)
        acc, n = [0, 0, 0], 0
        for yy in range(y0, y1):
            for xx in range(x0, x1):
                for k in range(3): acc[k] += src[yy][xx * 3 + k]
                n += 1
        put(X0 + x, Y0 + y, tuple(v // n for v in acc))

def text(s, x, y, scale, c):
    for ch in s:
        for j, row in enumerate(FONT[ch]):
            for i, bit in enumerate(row):
                if bit == '1': rect(x + i * scale, y + j * scale, scale, scale, c)
        x += 6 * scale
text("FANTA", 112, 30, 4, GOLD)
text("VINCENZO", 112, 70, 3, ORANGE)
rect(112, 98, 138, 2, GOLD)
write_png(sys.argv[2], W, H, px)
print("banner scritto")
