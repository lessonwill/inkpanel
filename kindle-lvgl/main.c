#include "lvgl.h"
#include <linux/input.h>
#include <linux/fb.h>
#include <sys/ioctl.h>
#include <sys/statvfs.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <time.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>

enum { W=1072,H=1448 };
static unsigned char image[H][W],saved[H][W];
static lv_color_t drawbuf[W*48];
static int touch=-1, page,utc, dark, redraw=1, interactive, simulate;
static volatile sig_atomic_t done;
static int x,y,down,slot, changed, frames;
static struct input_absinfo ax,ay;
static lv_obj_t *buttons[7];
static int nav;
static unsigned long long nav_until;
static time_t refresh_at;
static int screen_fd=-1;
static unsigned stride,origin;
#include "partial.h"
// The system clock and Wi-Fi / charging indicators redraw independently.
static int repair_header(void){
    enum { TH=128, COL=64 };
    unsigned char row[W];
    int left=W,right=0;
    for(int j=0;j<TH;j++){
        if(pread(screen_fd,row,W,origin+j*stride)!=W)return -1;
        if(!memcmp(row,image[j],W))continue;
        for(int i=0;i<W;i+=COL){
            int end=i+COL>W?W:i+COL;
            if(memcmp(row+i,image[j]+i,end-i)){
                if(i<left)left=i;
                if(end>right)right=end;
            }
        }
    }
    if(right<=left)return 0;
    if(send_region(image,(Region){left,0,right,TH},0))return -1;
    fprintf(stderr,"header restored x=%d..%d\n",left,right);
    return 1;
}
static const lv_font_t *small=&lv_font_montserrat_24,*medium=&lv_font_montserrat_32,*big=&lv_font_montserrat_48;
static unsigned long long ms(void){
    struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t);
    return (unsigned long long)t.tv_sec*1000+t.tv_nsec/1000000;
}
#include "sleep.h"
static void stop(int n){(void)n;done=1;}
static void flush(lv_disp_drv_t *d,const lv_area_t *a,lv_color_t *c){
    for(int j=a->y1;j<=a->y2;j++)for(int i=a->x1;i<=a->x2;i++,c++)
        image[j][i]=c->ch.red;
    if(lv_disp_flush_is_last(d))changed=1;
    lv_disp_flush_ready(d);
}
static int scale(int v,struct input_absinfo *axis,int size){
    int n=(v-axis->minimum)*(size-1)/(axis->maximum-axis->minimum);
    return n<0?0:n>=size?size-1:n;
}
static void input(lv_indev_drv_t *drv,lv_indev_data_t *data){
    (void)drv;
    struct input_event e;
    while(touch>=0 && read(touch,&e,sizeof e)==sizeof e){
        if(e.type==EV_ABS){
            awake_until=ms()+20000;
            if(e.code==ABS_MT_SLOT)slot=e.value;
            if(slot)continue;
            if(e.code==ABS_MT_TRACKING_ID)down=e.value>=0;
            if(e.code==ABS_MT_POSITION_X)x=scale(e.value,&ax,W);
            if(e.code==ABS_MT_POSITION_Y)y=scale(e.value,&ay,H);
        }
        if(e.type==EV_SYN && e.code==SYN_REPORT)break;
    }
    data->point.x=x;data->point.y=y;data->state=down?LV_INDEV_STATE_PRESSED:LV_INDEV_STATE_RELEASED;
}
static int battery(void){
    int n=-1;FILE *f=fopen("/sys/class/power_supply/max77696-battery/capacity","r");
    if(f){fscanf(f,"%d",&n);fclose(f);}return n;
}
static int should_exit_power(int percent,const char *state){
    return percent>=0 && percent<10 &&
        (!strcmp(state,"Discharging") || !strcmp(state,"Not charging"));
}
static int low_battery(void){
    int percent=battery();
    if(percent<0||percent>=10)return 0;
    // On this KPW3 charger/online can be 1 even when the battery is discharging.
    char state[48]={0};
    FILE *f=fopen("/sys/class/power_supply/max77696-battery/status","r");
    if(f){if(fgets(state,sizeof state,f))state[strcspn(state,"\r\n")]=0;fclose(f);}
    if(strcmp(state,"Discharging")&&strcmp(state,"Not charging")&&strcmp(state,"Charging")&&strcmp(state,"Full")){
        FILE *p=popen("lipc-get-prop com.lab126.powerd isCharging","r");
        int charging=-1;
        if(p){int ok=fscanf(p,"%d",&charging);if(pclose(p)==0&&ok==1&&charging==0)strcpy(state,"Not charging");}
    }
    if(!should_exit_power(percent,state))return 0;
    fprintf(stderr,"Exiting at %d%% (%s)\n",percent,state);
    return 1;
}
static lv_color_t shade(int k){return lv_color_hex((dark?255-k:k)*0x010101);}
static lv_obj_t *rect(int a,int b,int w,int h,int k,int radius){
    lv_obj_t *o=lv_obj_create(lv_scr_act());lv_obj_remove_style_all(o);
    lv_obj_clear_flag(o,LV_OBJ_FLAG_SCROLLABLE|LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(o,a,b);lv_obj_set_size(o,w,h);
    lv_obj_set_style_bg_color(o,shade(k),0);lv_obj_set_style_bg_opa(o,LV_OPA_COVER,0);
    lv_obj_set_style_radius(o,radius,0);return o;
}
static void label(int a,int b,int w,const char *s,const lv_font_t *font,int color,lv_text_align_t align){
    lv_obj_t *o=lv_label_create(lv_scr_act());lv_obj_remove_style_all(o);
    lv_obj_set_style_text_font(o,font,0);lv_obj_set_style_text_color(o,shade(color),0);
    lv_obj_set_style_text_align(o,align,0);lv_obj_set_width(o,w);lv_label_set_text(o,s);lv_obj_set_pos(o,a,b);
}
static int agenda_tap(void);
static void toggle_nav(lv_event_t *e){
    (void)e;
    if(agenda_tap())return;
    nav=!nav;nav_until=ms()+6000;redraw=1;
}
static void click(lv_event_t *e){
    int id=(int)(intptr_t)lv_event_get_user_data(e);
    if(id<3)page=id;
    if(id==3)done=1;
    if(id==4)utc=!utc;
    if(id==5)dark=!dark;
    if(id==6)page=3;
    nav=0;
    redraw=1;
}
static void button(int id,int a,int b,int w,const char *title,int active){
    lv_obj_t *o=buttons[id]=rect(a,b,w,112,active?0:234,20);
    lv_obj_add_flag(o,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(o,click,LV_EVENT_CLICKED,(void*)(intptr_t)id);
    label(a,b+36,w,title,medium,active?255:0,LV_TEXT_ALIGN_CENTER);
}
static void digit(int a,int b,int d){
    static const int masks[]={63,6,91,79,102,109,125,7,127,111};
    static const int pos[][4]={{12,0,136,22},{138,15,22,128},{138,155,22,128},
        {12,276,136,22},{0,155,22,128},{0,15,22,128},{12,138,136,22}};
    for(int i=0;i<7;i++)if(masks[d]&(1<<i))
        rect(a+pos[i][0],b+pos[i][1],pos[i][2],pos[i][3],0,9);
}
static void meter(int b,const char *name,const char *value,double fraction){
    label(64,b,390,name,medium,0,0);label(425,b,583,value,medium,0,LV_TEXT_ALIGN_RIGHT);
    rect(64,b+68,944,16,220,8);
    if(fraction>0 && fraction<=1)rect(64,b+68,(int)(944*fraction),16,0,8);
}
static void system_page(int power){
    char line[160],s[100];long total=0,free_k=0,cache=0,buffers=0;
    FILE *f=fopen("/proc/meminfo","r");
    if(f){while(fgets(line,sizeof line,f)){
        sscanf(line,"MemTotal: %ld",&total);sscanf(line,"MemFree: %ld",&free_k);
        sscanf(line,"Buffers: %ld",&buffers);sscanf(line,"Cached: %ld",&cache);
    }fclose(f);}
    long used=total-free_k-cache-buffers;
    snprintf(s,sizeof s,"%ld / %ld MiB",used/1024,total/1024);
    meter(420,"RAM in use",s,total?(double)used/total:0);
    struct statvfs fs;
    if(!statvfs("/mnt/us",&fs) && fs.f_blocks){
        double unit=fs.f_frsize/1073741824.;
        snprintf(s,sizeof s,"%.2f / %.2f GiB",(fs.f_blocks-fs.f_bfree)*unit,fs.f_blocks*unit);
        meter(600,"Storage used",s,1.-(double)fs.f_bfree/fs.f_blocks);
    }
    if(power>=0){snprintf(s,sizeof s,"%d%%",power);meter(780,"Battery",s,power/100.);}
    double uptime=0; f=fopen("/proc/uptime","r");
    if(f){fscanf(f,"%lf",&uptime);fclose(f);}
    snprintf(s,sizeof s,"Uptime     %ld h   %02ld min",(long)uptime/3600,(long)uptime/60%60);
    label(64,980,944,s,medium,0,0);
    label(64,1060,944,"ARMv7     /     Linux 3.0.35     /     1072 x 1448",small,70,0);
}
#include "quota.h"
static void render(void){
    char s[96];int power=battery();time_t t=time(NULL)+(utc?0:28800);
    struct tm tm;gmtime_r(&t,&tm);
    lv_obj_clean(lv_scr_act());memset(buttons,0,sizeof buttons);
    lv_obj_set_style_bg_color(lv_scr_act(),shade(255),0);
    if(page==3&&agenda_page>=0){agenda_block();lv_refr_now(NULL);redraw=0;return;}
    if(page==3)dashboard_header(&tm,power);
    else{
        label(64,65,600,"PAPERWHITE    /    03",small,0,0);
        if(power>=0){snprintf(s,sizeof s,"Battery   %d%%",power);label(650,65,358,s,small,0,LV_TEXT_ALIGN_RIGHT);}
        rect(64,125,944,3,0,0);
        label(64,195,940,page==0?"Clock":page==1?"System monitor":"Settings",big,0,0);
    }
    if(page==0){
        strftime(s,sizeof s,"%A,  %d %B %Y",&tm);label(64,301,940,s,medium,40,0);
        digit(128,510,tm.tm_hour/10);digit(312,510,tm.tm_hour%10);
        rect(522,587,28,28,0,14);rect(522,705,28,28,0,14);
        digit(600,510,tm.tm_min/10);digit(784,510,tm.tm_min%10);
        label(64,888,944,utc?"UTC":"Beijing    /    UTC +8",medium,0,LV_TEXT_ALIGN_CENTER);
        for(int i=0;i<60;i++)rect(64+16*i,1020,4,i%5?20:38,i<=tm.tm_min?0:206,0);
        rect(61+16*tm.tm_min,995,10,10,0,5);
    }else if(page==1)system_page(power);
    else if(page==3)quota_page();
    else{
        label(64,418,420,"Time zone",medium,0,0);button(4,520,380,488,utc?"UTC":"Beijing  +8",1);
        label(64,630,420,"Appearance",medium,0,0);button(5,520,592,488,dark?"Dark":"Light",1);
        label(64,860,944,"Tap a value to change it for this session.",small,40,0);
        label(64,930,944,"Exit restores the previous screen.",small,40,0);
    }
    if(nav){
    rect(0,1172,W,H-1172,255,0);
    rect(64,1188,944,2,0,0);
    button(6,64,1240,184,"Codex",page==3);button(0,260,1240,162,"Clock",page==0);
    button(1,434,1240,196,"System",page==1);
    button(2,642,1240,214,"Settings",page==2);button(3,868,1240,140,"Exit",0);
    }
    lv_refr_now(NULL);redraw=0;
}
static int prepare(void){
    struct fb_var_screeninfo v;struct fb_fix_screeninfo f;
    int fb=open("/dev/fb0",O_RDONLY|O_CLOEXEC);
    if(fb<0||ioctl(fb,FBIOGET_VSCREENINFO,&v)||ioctl(fb,FBIOGET_FSCREENINFO,&f)||
       v.xres!=W||v.yres!=H||v.bits_per_pixel!=8)return 1;
    for(int i=0;i<H;i++)
        if(pread(fb,saved[i],W,(v.yoffset+i)*f.line_length+v.xoffset)!=W)return 1;
    screen_fd=fb;stride=f.line_length;origin=v.yoffset*stride+v.xoffset;
    touch=open("/dev/input/event1",O_RDONLY|O_NONBLOCK|O_CLOEXEC);
    if(touch<0||ioctl(touch,EVIOCGABS(ABS_MT_POSITION_X),&ax)||ioctl(touch,EVIOCGABS(ABS_MT_POSITION_Y),&ay)||
       ax.maximum<=ax.minimum||ay.maximum<=ay.minimum)return 1;
    fprintf(stderr,"Touch x=%d..%d y=%d..%d\n",ax.minimum,ax.maximum,ay.minimum,ay.maximum);
    if(ax.maximum>ay.maximum)return 1;
    return 0;
}
int main(int argc,char **argv){
    simulate=argc==2&&!strcmp(argv[1],"--test");
    trial=argc==2&&!strcmp(argv[1],"--trial");
    interactive=trial||(argc==2&&!strcmp(argv[1],"--live"));
    int probe=argc==2&&!strcmp(argv[1],"--probe");
    if(argc>1&&!probe&&!simulate&&!interactive)return 2;
    signal(SIGTERM,stop);signal(SIGINT,stop);signal(SIGHUP,stop);signal(SIGPIPE,SIG_IGN);
    if(!simulate && prepare()){perror("Screen or input not available");return 3;}
    if(probe)return 0;
    lv_init();
    static lv_disp_draw_buf_t buf;static lv_disp_drv_t disp;static lv_indev_drv_t dev;
    lv_disp_draw_buf_init(&buf,drawbuf,NULL,W*48);
    lv_disp_drv_init(&disp);disp.draw_buf=&buf;disp.flush_cb=flush;disp.hor_res=W;disp.ver_res=H;
    lv_disp_drv_register(&disp);lv_obj_clear_flag(lv_scr_act(),LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(lv_scr_act(),LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(lv_scr_act(),toggle_nav,LV_EVENT_CLICKED,NULL);
    lv_indev_drv_init(&dev);dev.type=LV_INDEV_TYPE_POINTER;dev.read_cb=input;
    lv_indev_drv_register(&dev);
    if(!simulate && ioctl(touch,EVIOCGRAB,1)){perror("Cannot grab touch");return 4;}
    unsigned long long last=ms(),power_due=0;
    // Observe the key without grabbing it. Powerd always owns the native action.
    int keyfd=simulate?-1:open("/dev/input/event0",O_RDONLY|O_NONBLOCK|O_CLOEXEC);
    int paused=0;
    unsigned long long check_state=0,report_activity=0,guard_until=0;
    awake_until=last+(trial?6500:20000);
    time_t next=0,checked=0;int rc=0,step=0;
    page=3;
    if(simulate){
        if(display_test())return 12;
        if(should_exit_power(10,"Discharging")||!should_exit_power(9,"Discharging")||
           should_exit_power(9,"Charging")||!should_exit_power(0,"Not charging")||
           should_exit_power(-1,"Discharging")||should_exit_power(9,"Unknown"))return 11;
        fprintf(stderr,"Power tests passed: 10%% keep, 9%% discharging exit, 9%% charging keep\n");
        char sample[8192]="header\n20\n";
        for(int i=0;i<20;i++)strcat(sample,"18:00   这是一条用于测试自动换行和完整显示的日历记录，长度超过四十八个字符，最后几个字符也必须保留在详情页中。\n");
        read_agenda(sample);
        if(agenda_count!=20||line_count<60||!strstr(agenda_text,"详情页"))return 9;
    }
    const int taps[][2]={{450,740},{840,1296},{210,1296},{540,1296},{300,600},{530,1296},{300,600},{720,1296},{710,430},{710,650},{300,600},{320,1296},{300,600},{160,1296},{300,600},{900,1296}};
    while(!done){
        unsigned long long now=ms();
        if(!simulate&&now>=power_due){
            if(low_battery())break;
            power_due=now+15000ULL;
        }
        if(!simulate){
            struct input_event key;
            while(keyfd>=0&&read(keyfd,&key,sizeof key)==sizeof key){
                if(key.type==EV_KEY&&key.code==KEY_POWER&&key.value==1){
                    guard_until=now+1500;check_state=0;
                }
            }
            if(now<guard_until){usleep(50000);continue;}
            if(now>=check_state){
                int active=native_active();
                check_state=now+(paused?1000:3000);
                if(active==0&&!paused){
                    fprintf(stderr,"Native sleep: pause dashboard\n");
                    paused=1;nav=0;down=0;
                }else if(active==1&&paused){
                    fprintf(stderr,"Native wake: resume dashboard\n");
                    paused=0;prev_page=-1;redraw=1;next=0;
                    awake_until=now+20000;net_ready=now+3500;
                    report_activity=0;
                }
                if(active==1&&elapsed_ms()>=report_activity){
                    if(!system("lipc-set-prop -i com.lab126.powerd touchScreenSaverTimeout 1"))
                        report_activity=elapsed_ms()+120000;
                }
            }
            if(paused){usleep(200000);continue;}
        }
        lv_tick_inc((uint32_t)(now-last));last=now;
        if(nav&&!down&&now>=nav_until){nav=0;redraw=1;}
        if(!down&&(time(NULL)>=next||clean_needed(elapsed_ms())))redraw=1;
        lv_timer_handler();
        if(!simulate)poll_quota();
        if(done)break;
        if(redraw&&!down){
            render();next=page==1?time(NULL)+10:(time(NULL)/60+1)*60;
            if(simulate&&frames<5&&agenda_page!=((int[]){-1,0,1,0,-1})[frames])return 10;
            if(!changed){rc=5;break;}
            changed=0;frames++;
            fprintf(stderr,"frame %d page %d utc %d dark %d\n",frames,page,utc,dark);
            if(present(elapsed_ms(),page==3?agenda_page:-1)){rc=6;break;}
            if(simulate&&memcmp(previous,image,sizeof image))return 13;
        }
        time_t sec=time(NULL);
        if(!simulate&&!down&&sec!=checked){
            checked=sec;
            repair_header();
        }
        if(simulate){
            if(step>=2*(int)(sizeof taps/sizeof *taps)){rc=7;break;}
            x=taps[step/2][0];y=taps[step/2][1];down=!(step%2);step++;
            usleep(45000);
        }else{
            if(interactive&&!done&&!down&&!nav&&!redraw&&page==3&&agenda_page<0&&
               fetch_pid<=0&&sec<refresh_at&&now>=awake_until){
                if(repair_header()!=0){
                    awake_until=ms()+500;continue;
                }
                if(trial&&cycles>=5){
                    fprintf(stderr,"trial complete cycles=%d network_ok=%d failed=%d\n",cycles,net_ok,net_fail);
                    if(net_fail||net_ok<4)rc=15;
                    break;
                }
                int result=nap();
                unsigned long long wake=ms();
                if(result){
                    power_due=0;redraw=1;next=0;checked=0;check_state=0;
                    net_ready=wake+3500;
                    awake_until=wake+(result>0?5500:30000);
                    if(trial&&result<0){rc=14;break;}
                    if(trial&&(cycles<=2||cycles==5))refresh_at=0;
                }else awake_until=wake+15000;
            }
            usleep(15000);
        }
    }
    if(simulate)return !rc && frames==16 && page==3 && utc && dark && done?0:7;
    if(fetch_pid>0){kill(fetch_pid,SIGTERM);waitpid(fetch_pid,NULL,0);close(fetch_fd);}
    if(keyfd>=0)close(keyfd);
    if(!paused&&native_active()!=0&&show(saved))rc=8;
    ioctl(touch,EVIOCGRAB,0);close(touch);close(screen_fd);
    fprintf(stderr,"Touch released, restore status %d\n",rc);
    return rc;
}

