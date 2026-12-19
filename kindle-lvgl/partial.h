/* Pixel rectangles use exclusive right and bottom edges. */
typedef struct {int l,t,r,b;} Region;
enum { TILE=32, MAX_REGIONS=8, CLEAN_MS=3600000 };
static unsigned char previous[H][W];
static unsigned long long clean_due;
static int prev_page=-1,prev_detail=-1,prev_dark=-1;
static int area(Region a){return (a.r-a.l)*(a.b-a.t);}
static Region join(Region a,Region b){
    return (Region){a.l<b.l?a.l:b.l,a.t<b.t?a.t:b.t,
                    a.r>b.r?a.r:b.r,a.b>b.b?a.b:b.b};
}
static int send_region(unsigned char src[H][W],Region a,int flash){
    char cmd[128];
    snprintf(cmd,sizeof cmd,"/mnt/us/libkh/bin/fbink -q -w %s-g file=-,x=%d,y=%d",
             flash?"-f ":"",a.l,a.t);
    FILE *p=popen(cmd,"w");
    if(!p)return 1;
    size_t w=a.r-a.l;
    int failed=fprintf(p,"P5\n%d %d\n255\n",(int)w,a.b-a.t)<0;
    for(int j=a.t;!failed&&j<a.b;j++)failed=fwrite(src[j]+a.l,1,w,p)!=w;
    return pclose(p)!=0||failed;
}
static int show(unsigned char src[H][W]){
    return send_region(src,(Region){0,0,W,H},0);
}
// Keep far-apart changes separate. Avoid starting a process per tiny glyph.
static int collect(Region *list){
    int count=0;
    for(int t=0;t<H;t+=TILE){
        int b=t+TILE>H?H:t+TILE;
        for(int l=0;l<W;l+=TILE){
            int r=l+TILE>W?W:l+TILE,j=t;
            while(j<b&&!memcmp(image[j]+l,previous[j]+l,r-l))j++;
            if(j==b)continue;
            Region a={l,t,r,b};
            for(;;){
                int best=-1,cost=2*TILE*TILE+1;
                for(int i=0;i<count;i++){
                    Region box=join(a,list[i]);
                    int extra=area(box)-area(a)-area(list[i]);
                    if(extra<cost){cost=extra;best=i;}
                }
                if(best<0)break;
                a=join(a,list[best]);list[best]=list[--count];
            }
            list[count++]=a;
            if(count>MAX_REGIONS){
                int u=0,v=1,min=W*H+1;
                for(int i=0;i<count;i++)for(int k=i+1;k<count;k++){
                    int cost=area(join(list[i],list[k]))-area(list[i])-area(list[k]);
                    if(cost<min){min=cost;u=i;v=k;}
                }
                list[u]=join(list[u],list[v]);list[v]=list[--count];
            }
        }
    }
    return count;
}
static int clean_needed(unsigned long long now){return clean_due&&now>=clean_due;}
static int present(unsigned long long now,int detail){
    Region list[MAX_REGIONS+1],whole={0,0,W,H};
    int flash=clean_needed(now);
    int full=flash||prev_page!=page||prev_detail!=detail||prev_dark!=dark;
    int n=full?0:collect(list),sum=0;
    for(int i=0;i<n;i++)sum+=area(list[i]);
    if(full||sum>W*H*3/5){full=1;n=1;list[0]=whole;sum=W*H;}
    if(!n){
        if(!simulate)fprintf(stderr,"display unchanged; skipped\n");
        return 0;
    }
    for(int i=0;i<n;i++){
        Region a=list[i];
        if(!simulate&&send_region(image,a,flash)){
            if(full||show(image))return 1;
            fprintf(stderr,"partial failed; full recovery\n");
            memcpy(previous,image,sizeof previous);break;
        }
        for(int j=a.t;j<a.b;j++)memcpy(previous[j]+a.l,image[j]+a.l,a.r-a.l);
    }
    if(!simulate){
        fprintf(stderr,"display %s regions=%d pixels=%d/%d\n",flash?"flash":full?"full":"partial",n,sum,W*H);
        // Check the first live updates without logging any screen contents.
        if(!full&&frames<=10){
            unsigned char line[W];int ok=1;
            for(int i=0;i<n&&ok;i++){
                Region a=list[i];int w=a.r-a.l;
                for(int j=a.t;j<a.b;j++)
                    if(pread(screen_fd,line,w,origin+j*stride+a.l)!=w||memcmp(line,image[j]+a.l,w)){ok=0;break;}
            }
            fprintf(stderr,"region readback %s\n",ok?"OK":"mismatch");
            if(!ok&&show(image))return 1;
        }
    }
    if(!clean_due||flash)clean_due=now+CLEAN_MS;
    prev_page=page;prev_detail=detail;prev_dark=dark;
    return 0;
}
static int display_test(void){
    Region a[MAX_REGIONS+1];
    if(collect(a))return 1;
    image[0][0]=image[0][32]=image[H-1][W-1]=1;
    if(collect(a)!=2)return 2;
    memset(image,0,sizeof image);
    if(present(1,-1)||clean_needed(CLEAN_MS)||!clean_needed(CLEAN_MS+1))return 3;
    for(int i=0;i<50;i++)image[(i*131)%H][(i*97)%W]^=127;
    if(present(2,-1)||memcmp(previous,image,sizeof image)||collect(a))return 4;
    if(present(CLEAN_MS+1,-1)||clean_due!=2ULL*CLEAN_MS+1)return 5;
    prev_page=-1;clean_due=0;
    memset(image,0,sizeof image);memset(previous,0,sizeof previous);
    fprintf(stderr,"Display test OK: merge, corners, skip, rebuild, hour\n");
    return 0;
}
