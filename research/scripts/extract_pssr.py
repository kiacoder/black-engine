import fitz, sys
p = fitz.open(sys.argv[1])
print('PAGES', len(p))
for i, page in enumerate(p):
    print(f'\n---PAGE {i+1}---\n{page.get_text()}')
