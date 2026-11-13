import fitz, sys
for n, page in enumerate(fitz.open(sys.argv[1]), 1):
    text = page.get_text().strip()
    if text and any(k in text.lower() for k in ('grading', 'quality', 'results', 'gpu time', 'memory')):
        print(n, text[:500].replace('\n', ' | '))
