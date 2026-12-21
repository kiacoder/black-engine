from PIL import Image,ImageDraw,ImageFont
from pathlib import Path
import sys
p=Path(sys.argv[1])
sheet=Image.new("RGB",(1328,1108),"#111722")
d=ImageDraw.Draw(sheet)
f=lambda n: ImageFont.truetype(r"C:\Windows\Fonts\segoeui.ttf",n)
d.text((16,12),"CABINET EDITABILITY TEST  /  FIXED CAMERAS",font=f(26),fill="#f3f7ff")
d.text((16,52),"BEFORE  /  VERTICAL PULL",font=f(20),fill="#a9c7e0")
d.text((672,52),"AFTER  /  HORIZONTAL TAB",font=f(20),fill="#a9c7e0")
for col,variant in enumerate(("before","after")):
  for row,view in enumerate(("front","angle")):
    with Image.open(p / (variant+"-"+view+".png")) as im:
      sheet.paste(im.convert("RGB"),(16+656*col,80+512*row))
d.text((16,1095),"",font=f(12))
sheet.save(p/"Cabinet-Before-After.png")