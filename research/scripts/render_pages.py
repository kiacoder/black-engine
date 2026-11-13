import fitz, sys
from pathlib import Path
pdf = fitz.open(sys.argv[1])
out = Path(sys.argv[2])
for n in map(int, sys.argv[3:]):
    page = pdf[n - 1]
    page.get_pixmap(matrix=fitz.Matrix(1.5, 1.5), alpha=False).save(out / f'page-{n:02}.png')
