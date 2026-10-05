"""neon_mask.png: the neon horse (saturated blue/violet/cyan light, left side).
window_mask.png: warm lit panes of the saloon windows (battery)."""
import numpy as np
from PIL import Image
a = np.asarray(Image.open('resources/images/bg.png').convert('RGB')).astype(int)
R, G, B = a[..., 0], a[..., 1], a[..., 2]
H, W = R.shape
yy, xx = np.mgrid[0:H, 0:W]
gray = (R == G) & (G == B)
neon = (B >= 170) & ~gray & (xx < 92) & (yy < 175) & ~((xx >= 40) & (yy > 150)) & ~((xx >= 52) & (xx < 92) & (yy >= 88) & (yy < 145))
neon |= (R >= 170) & (B >= 170) & (G <= 85) & (xx < 30) & (yy > 100) & (yy < 180)  # magenta tubes
warm = (R >= 170) & (B <= 85) & (G >= 85)
win = warm & (((xx >= 156) & (yy >= 66) & (yy < 94)) | ((xx >= 158) & (yy >= 96) & (yy < 150)))
for m, name in ((neon, 'neon_mask'), (win, 'window_mask')):
    Image.fromarray((m * 255).astype('uint8')).convert('1').save(f'resources/images/{name}.png')
    print(name, m.sum())
prev = a.copy(); prev[neon] = [0, 255, 0]; prev[win] = [255, 0, 0]
Image.fromarray(prev.astype('uint8')).resize((600, 684), Image.NEAREST).save('/tmp/masks.png')
