from PIL import ImageFont,Image,ImageDraw
with open('panel_font.h','w',encoding='utf8') as out:
 print('typedef struct {const char *key; int advance,dx,dy; lv_img_dsc_t img;} Glyph;',file=out)
 for name,size,weight,chars in [
 ('clockface',169,600,'0123456789:'),
 ('weather',64,600,' 0123456789-°C晴少多云阴雾毛雨小中大雪阵雷冻暂无数据读取天气未知'),
 ('todayfont',84,600,' 0123456789-°C晴少多云阴雾毛雨小中大雪阵雷冻暂无数据读取天气未知'),
 ('forecast',28,500,' /0123456789-°C晴少多云阴雾毛雨小中大雪阵雷冻暂无数据读取天气未知'),
 ('caption',34,500,':0123456789-%°/深圳南山湿度缓存星期一二三四五六日月 UTC晴少多云阴雾毛雨小中大雪阵雷冻未知农历初廿十月一腊正二三四五六闰七八九周标普恒指上证数+.')]:
  f=ImageFont.truetype('Noto.ttf',size);f.set_variation_by_axes([weight])
  print('static const Glyph '+name+'[]={',file=out)
  for c in dict.fromkeys(chars):
   x,y,r,b=f.getbbox(c,anchor='ls')
   w=(r-x+1)//2*2;h=max(1,b-y)
   im=Image.new('L',(w,h));ImageDraw.Draw(im).text((-x,-y),c,font=f,anchor='ls',fill=255)
   a=im.tobytes()
   data=','.join(str((u&240)|(v>>4)) for u,v in zip(a[::2],a[1::2]))
   print('{"%s",%d,%d,%d,{.header.cf=LV_IMG_CF_ALPHA_4BIT,.header.w=%d,.header.h=%d,.data_size=%d,.data=(const uint8_t[]){%s}}},'%(c,round(f.getlength(c)),x,y,w,h,w*h//2,data),file=out)
  print('{0}};',file=out)

