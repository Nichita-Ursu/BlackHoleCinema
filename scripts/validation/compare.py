"""Compare broad image structure after HD rendering, 4:2:0 sampling and compression."""
import sys
from pathlib import Path

from PIL import Image, ImageChops, ImageStat


def reference(directory, frame):
    path = next(directory.rglob(f'f{frame:03d}.jpg'))
    with Image.open(path) as im:
        return im.convert('RGB').resize((240, 135), Image.Resampling.LANCZOS)


approved, decoded = map(Path, sys.argv[1:])
rows = ['frame,mean_abs_error_8bit,max_patch_error_8bit']
outliers = []
for f in (15,75,150,225,300,375,450,525,600,675,750,825,885):
    expected, actual = reference(approved, f), reference(decoded, f)
    delta = ImageChops.difference(expected, actual)
    mae = sum(ImageStat.Stat(delta).mean) / 3
    patch = delta.resize((16, 9), Image.Resampling.BOX).convert('L').getextrema()[1]
    rows.append(f'{f},{mae:.4f},{patch}')
    if mae > 9 or patch > 58:
        outliers.append(f)
text = '\n'.join(rows) + '\n'
print(text)
(decoded / 'comparison.csv').write_text(text, encoding='ascii')
if outliers:
    raise ValueError(f'Check these decoded frames against the approved preview: {outliers}')
