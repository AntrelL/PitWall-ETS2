# Draws assets/pitwall.ico: the checkered mark of the program over three sector bars. Needs Pillow.
from pathlib import Path
from PIL import Image, ImageDraw

def draw(n):
    k = 8                                               # drawn larger, then reduced
    s = n * k
    img = Image.new('RGBA', (s, s), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    u = s / 16
    d.rounded_rectangle((0, 0, s - 1, s - 1), radius=3 * u, fill=(23, 28, 34, 255), outline=(74, 87, 102, 255), width=max(k, int(u * .35)))
    cell = 2.5 * u
    for y in range(3):
        for x in range(4):
            if (x + y) % 2 == 0:
                d.rectangle((3 * u + x * cell, 2.5 * u + y * cell, 3 * u + (x + 1) * cell - 1, 2.5 * u + (y + 1) * cell - 1), fill=(238, 241, 244, 255))
    for i, c in enumerate([(198, 123, 255), (61, 220, 132), (255, 207, 64)]):
        x = 3 * u + i * 3.5 * u
        d.rectangle((x, 11.25 * u, x + 3 * u - 1, 13.25 * u), fill=c + (255,))
    return img.resize((n, n), Image.LANCZOS)

sizes = [16, 20, 24, 32, 40, 48, 64, 128, 256]
images = [draw(n) for n in sizes]
out = Path(__file__).parent.parent / 'assets' / 'pitwall.ico'
images[-1].save(out, sizes=[(n, n) for n in sizes], append_images=images[:-1])
images[-1].save(Path(__file__).parent.parent / 'docs' / 'images' / 'logo.png')
print(out, out.stat().st_size)
