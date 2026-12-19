#include "panel_font.h"
static int typeset(const Glyph *font,int x0,int baseline,const char *str,int paint){
    int a=x0;
    while(*str){
        const Glyph *g=font;
        while(g->key&&strncmp(g->key,str,strlen(g->key)))g++;
        if(!g->key){str++;continue;}
        if(paint&&*str!=' '){
            lv_obj_t *o=lv_img_create(lv_scr_act());
            lv_img_set_src(o,&g->img);
            lv_obj_set_style_img_recolor(o,shade(0),0);
            lv_obj_set_style_img_recolor_opa(o,LV_OPA_COVER,0);
            lv_obj_clear_flag(o,LV_OBJ_FLAG_CLICKABLE);
            lv_obj_set_pos(o,a+g->dx,baseline+g->dy);
        }
        a+=g->advance;str+=strlen(g->key);
    }
    return a-x0;
}
static void centered(const Glyph *font,int center,int baseline,const char *str){
    typeset(font,center-typeset(font,0,0,str,0)/2,baseline,str,1);
}
static const char *conditions(int code){
    switch(code){
    case 0:return "晴";case 1:return "少云";case 2:return "多云";case 3:return "阴";
    case 45:case 48:return "雾";
    case 51:case 53:case 55:return "毛毛雨";
    case 56:case 57:case 66:case 67:return "冻雨";
    case 61:return "小雨";case 63:return "中雨";case 65:return "大雨";
    case 71:return "小雪";case 73:return "中雪";case 75:return "大雪";case 77:return "雪";
    case 80:case 81:case 82:return "阵雨";
    case 85:case 86:return "阵雪";
    case 95:case 96:case 99:return "雷阵雨";
    default:return "未知";
    }
}
#include "almanac.h"
static void dashboard_header(struct tm *tm,int power){
    char s[96];
    const char *week[]={"日","一","二","三","四","五","六"};
    snprintf(s,sizeof s,"%d月%d日   星期%s%s",tm->tm_mon+1,tm->tm_mday,week[tm->tm_wday],utc?" UTC":"");
    centered(caption,290,98,s);
    strftime(s,sizeof s,"%H:%M",tm);
    centered(clockface,290,290,s);
    rect(537,42,2,380,158,0);
    centered(caption,790,59,"深圳南山");
    if(wx.at>0&&time(NULL)-wx.at<86400){
        int old=wx.stale||unreachable||time(NULL)-wx.at>2400;
        snprintf(s,sizeof s,"%d°C %s",wx.temp,conditions(wx.code));
        centered(typeset(todayfont,0,0,s,0)<=452?todayfont:weather,790,161,s);
        if(old){
            time_t t=wx.at+(utc?0:28800);struct tm then;gmtime_r(&t,&then);
            snprintf(s,sizeof s,"缓存 %02d-%02d  %02d:%02d",then.tm_mon+1,then.tm_mday,then.tm_hour,then.tm_min);
        }else snprintf(s,sizeof s,"湿度 %d%%    %d° / %d°",wx.rh,wx.low,wx.high);
        centered(caption,790,222,s);
    }else centered(weather,790,164,fetch_pid>0?"读取天气":"暂无数据");
    almanac();
    agenda_block();

    if(power>=0){snprintf(s,sizeof s,"%d%%",power);label(775,18,233,s,small,0,LV_TEXT_ALIGN_RIGHT);}
}


