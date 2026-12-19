from pathlib import Path
import subprocess,tempfile
source=Path('quota.h').read_text(encoding='utf-8-sig')
poll=source[source.index("static void poll_quota"):source.index("static void nas_page_block")]
prefix=r"""
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <assert.h>
#include <sys/wait.h>
#include <time.h>
enum {CAPACITY=262144};
static int fetch_pid,fetch_fd,unreachable,net_fail,net_ok,page=3,redraw,done,carrier;
static unsigned long long tick,net_ready;
static time_t refresh_at;
static struct {int valid;} nas;
static int node_is(const char *p,const char *v){return carrier;}
static unsigned long long ms(void){return tick;}
static int decode_usage(char *s){return *s=='1';}
static int result;
static int fake_request(void){
    if(result==0)write(1,"1",1);
    _exit(result);
}
"""
checks=r"""
static void run(int code){
    result=code;
    poll_quota();
    assert(fetch_pid>0);
    while(fetch_pid>0){usleep(1000);poll_quota();}
}
int main(void){
    poll_quota();assert(!fetch_pid);
    carrier=1;tick=500;
    run(28);
    assert(!unreachable&&net_ready==3500);
    tick=3499;poll_quota();assert(!fetch_pid);
    tick=3500;run(28);
    assert(!unreachable&&net_ready==9500);
    tick=9500;run(0);
    assert(net_ok==1&&!net_fail&&!unreachable&&refresh_at>time(NULL));
    refresh_at=0;
    run(28);tick+=3000;run(28);tick+=6000;run(28);
    assert(unreachable&&net_fail==1&&refresh_at>time(NULL));
    refresh_at=0;run(0);
    assert(net_ok==2&&!unreachable);
    puts("PASS: link wait, two timeouts, backoff, retry success, offline and recovery");
}
"""
with tempfile.TemporaryDirectory() as d:
    import re
    poll=re.sub(r'execl\([^;]+;', 'fake_request();',poll)
    assert 'execl(' not in poll
    subprocess.run(['gcc','-x','c','-o',d+'/retry','-'],input=prefix+poll+checks,text=True,check=True)
    subprocess.run([d+'/retry'],timeout=8,check=True)
