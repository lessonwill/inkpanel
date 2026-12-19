static int battery(void);
/* KPW3: only use the verified, normally idle second MAX77696 alarm. */
#define RTC "/sys/class/rtc/rtc1/"
#define ALARM RTC "wakealarm"
static int trial,cycles,net_ok,net_fail;
static unsigned long long awake_until,net_ready;
static unsigned long long elapsed_ms(void){
    struct timespec t;
    if(!clock_gettime(CLOCK_BOOTTIME,&t))return (unsigned long long)t.tv_sec*1000+t.tv_nsec/1000000;
    return ms();
}
static int read_node(const char *path,char *out,int size){
    int fd=open(path,O_RDONLY|O_CLOEXEC);
    if(fd<0)return -1;
    int n=read(fd,out,size-1);close(fd);
    if(n<0)return -1;
    out[n]=0;out[strcspn(out,"\r\n")]=0;
    return (int)strlen(out);
}
static int node_is(const char *path,const char *expected){
    char s[96];return read_node(path,s,sizeof s)>=0&&!strcmp(s,expected);
}
static int put_node(const char *path,const char *s){
    int fd=open(path,O_WRONLY|O_CLOEXEC);
    if(fd<0)return 0;
    int ok=write(fd,s,strlen(s))==(ssize_t)strlen(s);close(fd);return ok;
}
static int on_battery(void){
    return node_is("/sys/class/power_supply/max77696-charger/present","0")&&
           node_is("/sys/class/power_supply/max77696-battery/status","Discharging");
}
static int native_active(void){
    char state[64]={0};
    FILE *p=popen("lipc-get-prop com.lab126.powerd state","r");
    if(!p)return -1;
    int valid=fscanf(p,"%63s",state)==1;
    if(pclose(p)||!valid)return -1;
    return !strcmp(state,"active");
}
static int can_sleep_now(void){
    return node_is(RTC "name","max77696-rtc.1")&&node_is(RTC "device/power/wakeup","enabled")&&
           node_is("/sys/class/rtc/rtc0/wakealarm","")&&node_is(ALARM,"")&&on_battery()&&battery()>=10;
}
static int nap(void){
    char text[64],target[64];
    if(!can_sleep_now()||native_active()!=1||read_node(RTC "since_epoch",text,sizeof text)<=0)return 0;
    long long start=atoll(text),wall=time(NULL);
    if(start<1700000000||llabs(start-wall)>2)return 0;
    long long until=(wall/60+1)*60;
    if(until-start<12)return 0;
    snprintf(target,sizeof target,"%lld",until);
    if(!put_node(ALARM,target))return 0;
    int ok=0;
    unsigned long long before=ms();
    if(node_is(ALARM,target)&&!done&&on_battery()&&time(NULL)<until-5){
        fprintf(stderr,"sleep start=%lld target=%lld\n",start,until);
        ok=put_node("/sys/power/state","mem");
    }
    long long end=time(NULL);
    if(node_is(ALARM,target))put_node(ALARM,"0");
    if(!ok)return 0;
    long long asleep=(end-wall)*1000-(long long)(ms()-before);
    fprintf(stderr,"resume %d wall=%lld elapsed=%lld sleep_ms~%lld alarm_free=%d\n",
        cycles+1,end,end-wall,asleep,node_is(ALARM,""));
    if(end<until-1||end>until+6||asleep<5000)return -1;
    cycles++;
    return 1;
}

