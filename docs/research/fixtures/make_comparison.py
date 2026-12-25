from PIL import Image,ImageDraw
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[3]/'tools'))
from portable_font import portable_font
p=Path(sys.argv[1])
sheet=Image.new("RGB",(1328,1108),"#111722")
d=ImageDraw.Draw(sheet)
f=lambda n: portable_font(n)
d.text((16,12),"CABINET EDITABILITY TEST  /  FIXED CAMERAS",font=f(26),fill="#f3f7ff")
d.text((16,52),"BEFORE  /  VERTICAL PULL",font=f(20),fill="#a9c7e0")
d.text((672,52),"AFTER  /  HORIZONTAL TAB",font=f(20),fill="#a9c7e0")
for col,variant in enumerate(("before","after")):
  for row,view in enumerate(("front","angle")):
    with Image.open(p / (variant+"-"+view+".png")) as im:
      sheet.paste(im.convert("RGB"),(16+656*col,80+512*row))
d.text((16,1095),"",font=f(12))
sheet.save(p/"Cabinet-Before-After.png")