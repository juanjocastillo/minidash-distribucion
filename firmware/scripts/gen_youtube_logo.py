from PIL import Image
from pathlib import Path
import sys

if len(sys.argv) < 3:
    print("usage: python gen_youtube_logo.py <input_png> <output_c>")
    raise SystemExit(1)

src = Path(sys.argv[1]).resolve()
out = Path(sys.argv[2]).resolve()

img = Image.open(src).convert("RGBA")
# Fit nicely inside 44x28 badge
img = img.resize((30, 21), Image.LANCZOS)

w, h = img.size
px = img.load()

vals = []
for y in range(h):
    for x in range(w):
        r, g, b, a = px[x, y]
        rgb565 = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)
        lo = rgb565 & 0xFF
        hi = (rgb565 >> 8) & 0xFF
        vals.extend([lo, hi, a])

lines = []
for i in range(0, len(vals), 24):
    chunk = vals[i:i+24]
    lines.append("  " + ", ".join(f"0x{v:02x}" for v in chunk) + ",")

content = f'''#include <lvgl.h>

#ifndef LV_ATTRIBUTE_MEM_ALIGN
#define LV_ATTRIBUTE_MEM_ALIGN
#endif

#ifndef LV_ATTRIBUTE_IMG_YOUTUBE_LOGO
#define LV_ATTRIBUTE_IMG_YOUTUBE_LOGO
#endif

const LV_ATTRIBUTE_MEM_ALIGN LV_ATTRIBUTE_LARGE_CONST LV_ATTRIBUTE_IMG_YOUTUBE_LOGO uint8_t youtube_logo_map[] = {{
{chr(10).join(lines)}
}};

const lv_img_dsc_t youtube_logo = {{
  .header.cf = LV_IMG_CF_TRUE_COLOR_ALPHA,
  .header.always_zero = 0,
  .header.reserved = 0,
  .header.w = {w},
  .header.h = {h},
  .data_size = {len(vals)},
  .data = youtube_logo_map,
}};
'''
out.write_text(content, encoding='utf-8')
print(f'written: {out} {w}x{h}')
