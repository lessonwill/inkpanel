#include <sys/wait.h>
/* Epoch, stale flag, 1-2 (minutes, used%, reset) triples, optional count and expiry. */
typedef struct {int minutes,used;long long reset;} Window;
static struct {long long stamp,expires;int count,stale,resets;Window w[2];} quota;
static int fetch_fd=-1,unreachable;
static pid_t fetch_pid;
static struct {int valid,cpu,ram,volume,free_gib;long uptime;} nas;
static struct {long long at;int temp,rh,code,low,high,stale;} wx;
static int future[3][4],quotes[3][2];
#include "agenda.h"
#include "dashboard.h"
static int decode_usage(char *s){
    read_agenda(s);
    char *sep=strchr(s,'|');
    if(sep){
        *sep=0;
        int cpu,ram,vol,gib;long up;
        if(sscanf(sep+1,"%d %d %d %d %ld",&cpu,&ram,&vol,&gib,&up)!=5)return 0;
        nas.cpu=cpu;nas.ram=ram;nas.volume=vol;nas.free_gib=gib;nas.uptime=up;nas.valid=1;
        char *weather=strchr(sep+1,'|');
        if(!weather||sscanf(weather+1,"%lld %d %d %d %d %d %d",&wx.at,&wx.temp,&wx.rh,
            &wx.code,&wx.low,&wx.high,&wx.stale)!=7)wx.at=0;
        memset(future,0,sizeof future);memset(quotes,0,sizeof quotes);
        char *days=weather?strchr(weather+1,'|'):NULL,*market=strchr(sep+1,'#');
        for(int i=0,n=0;i<3&&days;i++){
            int *v=future[i];
            if(sscanf(days+1,"%d %d %d %d%n",v,v+1,v+2,v+3,&n)!=4){v[0]=0;break;}
            days+=n;
        }
        for(int i=0,n=0;i<3&&market;i++){
            if(sscanf(market+1,"%d %d%n",&quotes[i][0],&quotes[i][1],&n)!=2){quotes[i][0]=0;break;}
            market+=n;
        }
        if(!strncmp(s,"0 1 ",4)){quota.stale=1;return 1;}
    }
    Window a={0},b={0};long long stamp;int stale;
    int resets=-1;long long expires=0,m=0;
    int n=sscanf(s,"%lld %d %d %d %lld %d %lld %lld %d %lld",&stamp,&stale,&a.minutes,&a.used,&a.reset,&b.minutes,&m,&b.reset,&resets,&expires);
    if(n==7){resets=b.minutes;expires=m;n=5;}
    else if(n==10||n==8){if(m<0||m>100)return 0;b.used=(int)m;n=8;}
    if((n!=5&&n!=8)||stamp<=0||a.minutes<=0||a.used<0||a.used>100||
        (n==8&&(b.minutes<=0||b.used<0||b.used>100)))return 0;
    quota.stamp=stamp;quota.stale=stale;quota.count=n==5?1:2;
    quota.resets=resets;quota.expires=expires;
    quota.w[0]=a;quota.w[1]=b;return 1;
}
static void poll_quota(void){
    static char data[CAPACITY+1];
    static size_t used;
    static int retries;
    static time_t scheduled;
    static unsigned long long wifi_wait;
    if(fetch_pid>0){
        ssize_t k;
        while(used<CAPACITY&&(k=read(fetch_fd,data+used,CAPACITY-used))>0)used+=k;
        int status=0;
        if(waitpid(fetch_pid,&status,WNOHANG)==0)return;
        while(used<CAPACITY&&(k=read(fetch_fd,data+used,CAPACITY-used))>0)used+=k;
        data[used]=0;
        close(fetch_fd);fetch_fd=-1;fetch_pid=0;
        int failed=status!=0||!used||used>=CAPACITY||!decode_usage(data);
        if(failed&&retries<2){
            retries++;
            net_ready=ms()+3000*retries;
            fprintf(stderr,"NAS retry %d in %d seconds\n",retries,retries*3);
            return;
        }
        unreachable=failed;
        if(failed)net_fail++;else net_ok++;
        if(scheduled<=time(NULL))scheduled=(time(NULL)/60+5)*60;
        refresh_at=failed?(time(NULL)/60+1)*60:scheduled;
        fprintf(stderr,"NAS %s at=%lld retries=%d scheduled=%lld\n",failed?"failed":"OK",(long long)time(NULL),retries,(long long)refresh_at);
        retries=0;
        if(page==3)redraw=1;
        return;
    }
    if(page!=3||time(NULL)<refresh_at||done||ms()<net_ready)return;
    if(!node_is("/sys/class/net/wlan0/carrier","1")){
        if(!wifi_wait)wifi_wait=ms()+12000;
        if(ms()<wifi_wait){net_ready=ms()+500;return;}
    }
    wifi_wait=0;
    int io[2];if(pipe(io)){net_ready=ms()+3000;return;}
    fetch_pid=fork();
    if(!fetch_pid){
        close(io[0]);dup2(io[1],1);close(io[1]);
        execl("/bin/sh","sh","/mnt/us/extensions/InkPanel/fetch.sh",(char*)0);
        _exit(127);
    }
    close(io[1]);if(fetch_pid<0){close(io[0]);net_ready=ms()+3000;return;}
    used=0;fetch_fd=io[0];fcntl(fetch_fd,F_SETFL,O_NONBLOCK);if(!nas.valid||unreachable)redraw=1;
}
static void nas_page_block(void){
    char line[80];
    const int top=quota.count==2?1180:1156;
    rect(64,top,944,3,0,0);
    label(64,top+18,540,"Synology DS218+",medium,0,0);
    if(unreachable)strcpy(line,"Offline  /  last known");
    else if(!nas.valid)strcpy(line,"Waiting for NAS");
    else if(nas.uptime<0)strcpy(line,"Online");
    else snprintf(line,sizeof line,"Up   %ld d   %02ld h",nas.uptime/86400,nas.uptime/3600%24);
    label(546,top+23,462,line,small,30,LV_TEXT_ALIGN_RIGHT);
    const char *names[]={"CPU","RAM","Vol. 1"};
    int values[]={nas.cpu,nas.ram,nas.volume};
    for(int i=0;i<3;i++){
        int a=64+326*i,v=values[i],valid=nas.valid&&v>=0&&v<=100;
        label(a,top+86,130,names[i],small,20,0);
        if(valid)snprintf(line,sizeof line,"%d%%",v);else strcpy(line,"--");
        label(a+118,top+78,174,line,medium,0,LV_TEXT_ALIGN_RIGHT);
        rect(a,top+130,292,17,209,7);
        if(valid&&v>0)rect(a,top+130,292*v/100,17,0,7);
    }
    if(nas.valid&&nas.free_gib>=0){
        snprintf(line,sizeof line,"%d GiB free",nas.free_gib);
        label(540,top+168,468,line,small,50,LV_TEXT_ALIGN_RIGHT);
    }
}
static void dated_row(int b,const char *name,time_t stamp,const lv_font_t *font){
    char s[32];struct tm t;gmtime_r(&stamp,&t);
    label(445,b,204,name,font,40,LV_TEXT_ALIGN_RIGHT);
    strftime(s,sizeof s,"%Y-%m-%d",&t);
    label(660,b,228,s,font,40,LV_TEXT_ALIGN_RIGHT);
    strftime(s,sizeof s,"%H:%M",&t);
    label(900,b,108,s,font,40,LV_TEXT_ALIGN_RIGHT);
}
static void quota_page(void){
    char s[120],when[64];time_t now=time(NULL);int offset=utc?0:28800;
    int stale=quota.stale||unreachable||now-quota.stamp>660;
    const int dual=quota.count==2,space=(dual?831:908)-agenda_bottom();
    const int base=agenda_bottom()+(dual?19:22)+space/10;
    label(64,base,425,"Codex usage",medium,0,0);
    if(!quota.count)label(64,base+70,944,fetch_pid>0?"Reading from NAS...":"No Codex data",medium,0,0);
    for(int i=0;i<quota.count;i++){
        const Window w=quota.w[i];
        int b=base+59+space/5+i*(116+space/5);
        int bar=b+50+space/9,info=bar+20+space/5;
        if(w.minutes==10080)strcpy(s,"Weekly");
        else if(w.minutes==300)strcpy(s,"5 hours");
        else snprintf(s,sizeof s,"%d minutes",w.minutes);
        label(64,b,400,s,medium,0,0);
        snprintf(s,sizeof s,"%d%% left",100-w.used);
        label(470,b-12,538,s,big,0,LV_TEXT_ALIGN_RIGHT);
        rect(64,bar,944,12,220,6);
        int len=944*(100-w.used)/100;
        if(len)rect(64,bar,len,12,0,6);
        if(w.reset>0){
            dated_row(info,"Resets",(time_t)w.reset+offset,dual?small:medium);
            long long m=(w.reset-now+59)/60;
            if(w.reset<=now)strcpy(s,"Awaiting next window");
            else snprintf(s,sizeof s,"%lld d   %02lld h   %02lld min",m/1440,m/60%24,m%60);
            label(64,info,396,s,quota.count==2?small:medium,0,0);
        }else label(490,info,518,"Reset unavailable",small,50,LV_TEXT_ALIGN_RIGHT);
    }
    if(quota.count){
        int b=dual?1132:1102-space/7;
        
        if(quota.resets<0)strcpy(s,"Extra resets   --");
        else snprintf(s,sizeof s,"Extra resets   %d",quota.resets);
        label(64,b,430,s,medium,0,0);
        if(quota.resets>0){
            if(quota.expires>now){
                dated_row(b,quota.resets==1?"Expires":"Next expiry",(time_t)quota.expires+offset,medium);
            }else label(462,b,546,quota.expires?"Expiry reached":"Expiry unavailable",medium,40,LV_TEXT_ALIGN_RIGHT);
        }
    }
    nas_page_block();
    if(quota.count&&stale){
        time_t stamp=quota.stamp+offset;struct tm t;gmtime_r(&stamp,&t);
        strftime(when,sizeof when,"Last known  %Y-%m-%d %H:%M",&t);
        label(64,quota.count==2?1348:1324,468,when,small,0,0);
    }
    if(!nav)label(64,1401,944,"Open-Meteo    /    Yahoo Finance",small,75,LV_TEXT_ALIGN_CENTER);
}



