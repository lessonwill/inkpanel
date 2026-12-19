#include "lunar.h"
static void almanac(void){
    static const char *names[]={"初一","初二","初三","初四","初五","初六","初七","初八","初九","初十",
        "十一","十二","十三","十四","十五","十六","十七","十八","十九","二十",
        "廿一","廿二","廿三","廿四","廿五","廿六","廿七","廿八","廿九","三十"};
    const char *index[]={"标普500","恒指","上证指数"};
    char s[100];int today=(time(NULL)+28800)/86400;
    for(int i=sizeof months/sizeof months[0]-1;i>=0;i--){
        int day=today-months[i].day;
        if(day<0)continue;
        if(day<30){
            snprintf(s,sizeof s,"农历%s%s",months[i].name,names[day]);
            centered(caption,290,385,s);
        }
        break;
    }
    rect(574,252,434,2,160,0);
    for(int i=0;i<3;i++){
        int a=219+317*i,d=today+i+1;
        time_t stamp=(time_t)d*86400;struct tm dt;gmtime_r(&stamp,&dt);
        int row=303+56*i;
        snprintf(s,sizeof s,"%02d/%02d",dt.tm_mon+1,dt.tm_mday);
        typeset(forecast,574,row,s,1);
        int *v=future[i];
        int valid=v[0]==d&&time(NULL)-wx.at<86400;
        centered(forecast,770,row,valid?conditions(v[1]):"--");
        if(valid)snprintf(s,sizeof s,"%d° / %d°",v[2],v[3]);
        else strcpy(s,"--");
        typeset(forecast,1008-typeset(forecast,0,0,s,0),row,s,1);
        int date=quotes[i][0],bp=quotes[i][1];
        centered(caption,a,508,index[i]);
        if(date&&!unreachable)
            snprintf(s,sizeof s,"%s%d.%02d%%",bp<0?"-":bp>0?"+":"",abs(bp)/100,abs(bp)%100);
        else strcpy(s,"--");
        label(a-147,524,294,s,big,0,LV_TEXT_ALIGN_CENTER);
        if(i<2)rect(a+158,480,2,98,190,0);
    }
    rect(64,457,944,3,0,0);
    rect(64,600,944,3,0,0);
}

