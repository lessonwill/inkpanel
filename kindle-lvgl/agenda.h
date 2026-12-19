enum { CAPACITY=262144, PER_PAGE=16 };
static int agenda_count=-3,line_count,agenda_page=-1;
static char agenda_text[CAPACITY];
static struct {int start,end,indent;} rows[CAPACITY/4];
static unsigned char advances[21246];
static int glyph_id(uint32_t c){
    return c>=32&&c<127?(int)c-32:c>=0x3000&&c<0x3040?95+c-0x3000:
        c>=0xff01&&c<0xff60?159+c-0xff01:c>=0x4e00&&c<0xa000?254+c-0x4e00:31;
}
static void read_agenda(char *s){
    agenda_count=-3;line_count=0;
    char *p=strchr(s,'\n');
    if(!p)return;
    *p++=0;
    if(sscanf(p,"%d",&agenda_count)!=1){agenda_count=-2;return;}
    if(agenda_count<=0){agenda_page=-1;return;}
    FILE *f=fopen("agenda-tall.bin","rb");
    if(!f){agenda_count=-2;return;}
    strcpy(agenda_text,p);p=agenda_text;
    for(int i=0;i<agenda_count;i++){
        p=strchr(p,'\n');if(!p||!*++p)goto bad;
        int indent=0;
        while(*p&&*p!='\n'){
            if(line_count>=(int)(sizeof rows/sizeof rows[0]))goto bad;
            int width=indent;char *begin=p;
            while(*p&&*p!='\n'){
                uint32_t n=0;int id=glyph_id(_lv_txt_encoded_next(p,&n));
                if(!n)goto bad;
                if(!advances[id]){
                    if(fseek(f,id*449,SEEK_SET)||fread(advances+id,1,1,f)!=1)goto bad;
                }
                if(width+advances[id]>944)break;
                width+=advances[id];p+=n;
            }
            rows[line_count++]=(typeof(rows[0])){begin-agenda_text,p-agenda_text,indent};
            indent=144;
        }
    }
    if(agenda_page>=0&&agenda_page*PER_PAGE>=line_count)agenda_page=0;
    fclose(f);return;
bad:
    fclose(f);line_count=0;agenda_count=-2;agenda_page=-1;
}
static unsigned char pixels[PER_PAGE+1][64][118];
static lv_img_dsc_t strips[PER_PAGE+1];
static void agenda_line(FILE *font,int row,int top,const char *s,int indent){
    unsigned char glyph[449];int a=agenda_page>=0?indent:0;
    memset(pixels[row],0,sizeof pixels[row]);
    uint32_t off=0;
    while(s[off]&&a<944){
        int id=glyph_id(_lv_txt_encoded_next(s,&off));
        if(fseek(font,id*449,SEEK_SET)||fread(glyph,1,449,font)!=449)break;
        for(int y=0;y<64;y++)for(int x=0;x<56&&a+x<944;x++)
            if(glyph[1+7*y+x/8]&(128>>(x%8)))pixels[row][y][(a+x)/8]|=128>>((a+x)%8);
        a+=glyph[0];
    }
    strips[row]=(lv_img_dsc_t){.header.cf=LV_IMG_CF_ALPHA_1BIT,.header.w=944,.header.h=64,
        .data_size=sizeof pixels[row],.data=&pixels[row][0][0]};
    lv_obj_t *o=lv_img_create(lv_scr_act());lv_img_set_src(o,&strips[row]);
    lv_obj_set_style_img_recolor(o,shade(0),0);lv_obj_set_style_img_recolor_opa(o,255,0);
    lv_obj_clear_flag(o,LV_OBJ_FLAG_CLICKABLE);lv_obj_set_pos(o,64+(row?(944-a)/2:0),top);
}
static int agenda_bottom(void){
    if(unreachable||line_count<=1)return 792;
    if(quota.count==2)return 831;
    return line_count==2?847:908;
}
static int agenda_tap(void){
    if(page!=3)return 0;
    if(agenda_page>=0){
        if(y<1210|| (x>=374&&x<698))agenda_page=-1;
        else if(x<374&&agenda_page>0)agenda_page--;
        else if(x>=698&&(agenda_page+1)*PER_PAGE<line_count)agenda_page++;
    }else if(y>605&&y<agenda_bottom()&&line_count>0&&!unreachable)agenda_page=0;
    else return 0;
    nav=0;redraw=1;return 1;
}
static void agenda_block(void){
    FILE *font=fopen("agenda-tall.bin","rb");char s[100];
    const int detail=agenda_page>=0,compact=quota.count==2,n=unreachable?-2:agenda_count;
    int first=detail?agenda_page*PER_PAGE:0,limit=detail?PER_PAGE:compact?2:3;
    if(font){
        agenda_line(font,0,detail?55:622,"今日待办",0);
        if(n>0){
            int gap=detail?66:compact?66:70;
            int visible=line_count<limit?line_count:limit;
            int top=detail?149:(676+agenda_bottom()-64-gap*(visible-1))/2;
            for(int i=0;i<limit&&first+i<line_count;i++){
                int j=first+i,end=rows[j].end;char saved=agenda_text[end];agenda_text[end]=0;
                agenda_line(font,i+1,top+gap*i,
                            agenda_text+rows[j].start,rows[j].indent);
                agenda_text[end]=saved;
            }
        }else agenda_line(font,1,detail?170:702,n==0?"今天没有待办日程":n==-1?"待连接 Google 日历":n==-3?"正在同步日历":"日历同步暂不可用",0);
        fclose(font);
    }else label(64,635,480,"Calendar font missing",small,0,0);
    if(detail){
        snprintf(s,sizeof s,"%d / %d",agenda_page+1,(line_count+PER_PAGE-1)/PER_PAGE);
        label(500,65,508,s,medium,0,LV_TEXT_ALIGN_RIGHT);rect(64,127,944,3,0,0);
        const char *titles[]={"Prev","Back","Next"};
        for(int i=0;i<3;i++){
            int a=64+320*i,enabled=i==1||(i==0?agenda_page>0:first+limit<line_count);
            rect(a,1240,304,112,i==1?0:234,20);
            label(a,1276,304,titles[i],medium,i==1?255:enabled?0:148,LV_TEXT_ALIGN_CENTER);
        }
        return;
    }
    if(n>0)snprintf(s,sizeof s,"Google Calendar    %d%s",n,line_count>limit?"   >":"");
    else strcpy(s,"Google Calendar");
    label(500,641,508,s,small,55,LV_TEXT_ALIGN_RIGHT);
    rect(64,agenda_bottom(),944,3,0,0);
}
