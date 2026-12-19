from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
import subprocess,os,sys
os.chdir(Path(__file__).parent)
tools=Path('.').resolve()
os.environ.update(ZIG_GLOBAL_CACHE_DIR=str(tools/'.zig-global'),ZIG_LOCAL_CACHE_DIR=str(tools/'.zig-cache'))
cc=[os.environ.get('ZIG', 'zig'),'cc','-target','arm-linux-musleabi','-mcpu=cortex_a9','-Os','-ffunction-sections','-fdata-sections','-I.','-Ilvgl-8.3.11','-DLV_CONF_INCLUDE_SIMPLE']
root=Path('lvgl-8.3.11/src')
src=[p for p in root.rglob('*.c') if p.parent.name in ['core','misc','hal','sw','draw','widgets','extra','flex','grid'] or ('extra/widgets/' in p.as_posix())]
src += [root/'font'/('lv_font'+s+'.c') for s in ['','_fmt_txt','_montserrat_14','_montserrat_24','_montserrat_32','_montserrat_48']]
Path('obj').mkdir(exist_ok=True)
def compile(p):
    o=Path('obj')/(p.stem+'.o')
    if not o.exists() or o.stat().st_mtime<max(p.stat().st_mtime,Path('lv_conf.h').stat().st_mtime):
        subprocess.run(cc+['-c',str(p),'-o',str(o)],check=True)
    return str(o)
with ThreadPoolExecutor(4) as pool:
    objs=list(pool.map(compile,src))
print(len(objs),'LVGL objects')
if Path('main.c').exists() and '--lib' not in sys.argv:
    subprocess.run(cc+['-Wall','-static','-s','-Wl,--gc-sections','main.c',*objs,'-lm','-o','inkpanel'],check=True)
