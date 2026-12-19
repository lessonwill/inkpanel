from PIL import ImageFont,Image,ImageDraw
f=ImageFont.truetype("Noto.ttf",48); f.set_variation_by_axes([500])
with open("agenda-tall.bin","wb") as out:
 for c in [*range(32,127),*range(0x3000,0x3040),*range(0xff01,0xff60),*range(0x4e00,0xa000)]:
  im=Image.new("L",(100,168));d=ImageDraw.Draw(im)
  d.text((24,98),chr(c),font=f,anchor="ls",fill=255)
  mask=im.point(lambda v:255 if v>=100 else 0).convert("1")
  l,t,r,b=mask.getbbox() or (24,98,24,98)
  x=min(l,24)
  y=min(t,max(52,b-64))
  if r-x>56 or b-t>64:
   g=mask.crop((l,t,r,b));g.thumbnail((48,62))
   mask=Image.new("1",(56,64));mask.paste(g,(0,1));x=y=0
   w=g.width
  else:
   w=max(1,round(f.getlength(chr(c)))+24-x,r-x)
  out.write(bytes([w])+mask.crop((x,y,x+56,y+64)).tobytes())
print("all glyphs checked")


