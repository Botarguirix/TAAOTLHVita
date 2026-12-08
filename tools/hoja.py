import sys
from PIL import Image
o = Image.new('RGB', (1440, 544))
for i, f in enumerate(sys.argv[2:8]): o.paste(Image.open(f).resize((480, 272)), (i % 3 * 480, i // 3 * 272))
o.save(sys.argv[1])
