"""bg.png: the picture at a 100x100 art grid, dithered to Pebble colors, with
14 art px of extra night sky on top (room for the neon time sign)."""
import sys
sys.path.insert(0, '/work/tools')
from pebbleize import snap
from PIL import Image, ImageEnhance
img = Image.open('/work/input/stylized.png').convert('RGB')
small = img.resize((100, 100), Image.BOX)
small = ImageEnhance.Contrast(ImageEnhance.Color(small).enhance(1.35)).enhance(1.1)
art = Image.new('RGB', (100, 114), (0, 0, 0))
art.paste(small, (0, 14))
out = snap(art, 28).resize((200, 228), Image.NEAREST)
out.save('resources/images/bg.png')
