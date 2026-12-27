# programın kendi simgesi: siyah-beyaz döner düğme
import math
from PIL import Image, ImageDraw
S=512
im=Image.new('RGBA',(S,S),(0,0,0,0)); d=ImageDraw.Draw(im)
d.rounded_rectangle([8,8,S-8,S-8],radius=110,fill=(0,0,0,255),outline=(255,255,255,255),width=14)
d.arc([72,72,S-72,S-72],135,45,fill=(255,255,255,255),width=40)
d.ellipse([150,150,S-150,S-150],fill=(255,255,255,255))
a=math.radians(315); c=S/2
d.line([c+24*math.cos(a),c+24*math.sin(a),c+94*math.cos(a),c+94*math.sin(a)],fill=(0,0,0,255),width=30)
# küçük boyutlar klasik BMP olmalı (Windows onay penceresi gibi yerler PNG olanları göstermeyebilir)
import io, struct
def entry(n):
    p = im.resize((n, n), Image.LANCZOS)
    if n == 256:
        b = io.BytesIO(); p.save(b, 'PNG'); return b.getvalue()
    rows = b''.join(bytes(c for x in range(n) for c in (p.getpixel((x, y))[2], p.getpixel((x, y))[1], p.getpixel((x, y))[0], p.getpixel((x, y))[3])) for y in range(n - 1, -1, -1))
    mask = bytes(((n + 31) // 32) * 4 * n)
    return struct.pack('<IiiHHIIiiII', 40, n, n * 2, 1, 32, 0, len(rows), 0, 0, 0, 0) + rows + mask
sizes = [16, 20, 24, 32, 40, 48, 64, 256]
data = [entry(n) for n in sizes]
off = 6 + 16 * len(sizes)
head = struct.pack('<HHH', 0, 1, len(sizes))
for n, d in zip(sizes, data):
    head += struct.pack('<BBBBHHII', n % 256, n % 256, 0, 0, 1, 32, len(d), off); off += len(d)
open('ikon.ico', 'wb').write(head + b''.join(data))
