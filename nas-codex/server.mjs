import {spawn} from 'node:child_process';
import {createInterface} from 'node:readline';
import {createServer} from 'node:https';
import {timingSafeEqual,createHash} from 'node:crypto';
import {readFileSync,writeFileSync,renameSync,statfsSync} from 'node:fs';

let previousCPU, cpu=null;
function sampleCPU(){
  try{
    const counters=readFileSync('/proc/stat','utf8').split('\n')[0].trim().split(/\s+/).slice(1,9).map(Number);
    const total=counters.reduce((a,b)=>a+b,0), idle=counters[3]+counters[4];
    if(previousCPU&&total>previousCPU.total)
      cpu=Math.max(0,Math.min(100,Math.round(100*(1-(idle-previousCPU.idle)/(total-previousCPU.total)))));
    previousCPU={idle,total};
  }catch{cpu=null;}
}
function nasStats(){
  const stats={cpu,ram:null,volume:null,freeGiB:null,uptime:null};
  try{
    const mem=readFileSync('/proc/meminfo','utf8');
    const total=Number(mem.match(/^MemTotal:\s+(\d+)/m)[1]);
    const available=Number(mem.match(/^MemAvailable:\s+(\d+)/m)[1]);
    stats.ram=Math.round(100*(1-available/total));
    stats.uptime=Math.floor(parseFloat(readFileSync('/proc/uptime','utf8')));
  }catch{}
  try{
    // On this DS218+ the existing read-only TLS volume lives on /volume1.
    const f=statfsSync('/run/ink'), used=f.blocks-f.bfree;
    stats.volume=Math.ceil(100*used/(used+f.bavail));
    stats.freeGiB=Math.floor(f.bavail*f.bsize/1073741824);
  }catch{}
  return stats;
}

function resetSummary(r) {
  if(!Number.isSafeInteger(r?.availableCount)||r.availableCount<0)return null;
  const expiries=(r.credits??[]).filter(c=>c.status==='available'&&Number.isSafeInteger(c.expiresAt)&&c.expiresAt>0)
    .map(c=>c.expiresAt).sort((a,b)=>a-b);
  return {count:r.availableCount,expires:r.availableCount?expiries[0]??null:null};
}

function readLimits() {
  return new Promise((resolve,reject)=>{
    const child=spawn('codex',['app-server'],{stdio:['pipe','pipe','ignore'],windowsHide:true});
    const timer=setTimeout(()=>finish(null),30000);
    let ended=false;
    function finish(value) {
      if(ended)return;
      ended=true;
      clearTimeout(timer);
      child.stdin.end();
      child.kill();
      if(value)resolve(value); else reject(new Error('Codex usage unavailable'));
    }
    const send=msg=>child.stdin.write(JSON.stringify({jsonrpc:'2.0',...msg})+'\n');
    child.on('error',()=>finish(null));
    child.stdin.on('error',()=>finish(null));
    child.on('exit',()=>finish(null));
    createInterface({input:child.stdout}).on('line',line=>{
      if(ended)return;
      let msg;
      try{ msg=JSON.parse(line); }catch{return;}
      if(msg.error)return finish(null);
      if(msg.id===1){
        send({method:'initialized',params:{}});
        send({id:2,method:'account/rateLimits/read',params:{}});
      }
      if(msg.id===2){
        const r=msg.result;
        const limits=r?.rateLimitsByLimitId?.codex ?? r?.rateLimits;
        const windows=[limits?.primary,limits?.secondary].filter(w=>Number.isFinite(w?.usedPercent)&&w.windowDurationMins>0)
          .map(w=>({minutes:w.windowDurationMins,used:Math.max(0,Math.min(100,w.usedPercent)),reset:w.resetsAt??null}));
        finish(windows.length?{updated:Math.floor(Date.now()/1000),windows,resets:resetSummary(r.rateLimitResetCredits)}:null);
      }
    });
    send({id:1,method:'initialize',params:{clientInfo:{name:'inkpanel',title:'InkPanel',version:'1.0.0'}}});
  });
}
if(process.argv.includes('--once')){
  try{console.log(JSON.stringify(await readLimits()));}catch{console.error('Usage unavailable. Check codex login status.');process.exitCode=1;}
}else{
  let weather=null,weatherFailed=true;
  const weatherFile=process.env.CODEX_HOME+'/nanshan-weather.json';
  function validWeather(w){
    return w&&[w.at,w.temp,w.humidity,w.code,w.low,w.high].every(Number.isSafeInteger)
      &&w.at>0&&w.humidity>=0&&w.humidity<=100&&w.code>=0&&w.code<=99
      &&w.temp>=-60&&w.temp<=65&&w.low<=w.high;
  }
  try{
    const saved=JSON.parse(readFileSync(weatherFile,'utf8'));
    if(validWeather(saved))weather=saved;
  }catch{}
  async function loadWeather(){
    try{
      const response=await fetch('https://api.open-meteo.com/v1/forecast?latitude=22.533&longitude=113.930&current=temperature_2m,relative_humidity_2m,weather_code&daily=weather_code,temperature_2m_max,temperature_2m_min&timezone=Asia%2FShanghai&forecast_days=5&timeformat=unixtime',{signal:AbortSignal.timeout(12000)});
      if(!response.ok)throw Error('weather response');
      const {current:c,daily:d}=await response.json();
      const values=[c.time,c.temperature_2m,c.relative_humidity_2m,c.weather_code,d.temperature_2m_min[0],d.temperature_2m_max[0]];
      if(!values.every(Number.isFinite))throw Error('missing weather values');
      const [at,temp,humidity,code,low,high]=values.map(Math.round);
      const days=[1,2,3,4].map(i=>{
        const values=[d.time[i],d.weather_code[i],d.temperature_2m_min[i],d.temperature_2m_max[i]];
        if(!values.every(Number.isFinite))throw Error('missing forecast');
        const [date,condition,min,max]=values.map(Math.round);
        if(condition<0||condition>99||min>max||min< -60||max>65)throw Error('invalid forecast');
        return [Math.floor((date+28800)/86400),condition,min,max];
      });
      const w={at,temp,humidity,code,low,high,days};
      if(!validWeather(w))throw Error('invalid weather');
      weather=w;weatherFailed=false;
      writeFileSync(weatherFile+'.tmp',JSON.stringify(w),{mode:0o600});
      renameSync(weatherFile+'.tmp',weatherFile);
    }catch{weatherFailed=true;}
    setTimeout(loadWeather,weatherFailed?180000:900000);
  }
  loadWeather();
  const quotes=[[0,0],[0,0],[0,0]];
  async function loadQuotes(){
    await Promise.all(['^GSPC','^HSI','000001.SS'].map(async(symbol,i)=>{
      try{
        const url='https://query1.finance.yahoo.com/v8/finance/chart/'+encodeURIComponent(symbol)+'?range=1d&interval=5m';
        const resp=await fetch(url,{headers:{'User-Agent':'Mozilla/5.0'},signal:AbortSignal.timeout(12000)});
        if(!resp.ok)throw Error();
        const m=(await resp.json()).chart.result[0].meta;
        const {regularMarketPrice:price,previousClose:prev,regularMarketTime:t}=m;
        if(m.symbol!==symbol||![price,prev,t].every(v=>Number.isFinite(v)&&v>0)||Date.now()/1000-t>14*86400)throw Error();
        const date=new Intl.DateTimeFormat('en-US',{timeZone:i?'Asia/Shanghai':'America/New_York',day:'2-digit',month:'2-digit'}).format(new Date(t*1000));
        quotes[i]=[Number(date.replace('/','')),Math.round((price/prev-1)*10000)];
      }catch{quotes[i]=[0,0];}
    }));
    setTimeout(loadQuotes,300000);
  }
  loadQuotes();
  sampleCPU();
  let snapshot=nasStats();
  function updateNAS(){sampleCPU();snapshot=nasStats();}
  setTimeout(updateNAS,1000).unref();
  setInterval(updateNAS,300000).unref();
  const token=Buffer.from(readFileSync('/run/ink/key.sha256','utf8').trim(),'hex');
  if(token.length<32)throw new Error('Panel key too short');
  let last=null,failed=true;
  const cache=process.env.CODEX_HOME+'/inkpanel-usage.json';
  try{
    const prev=JSON.parse(readFileSync(cache,'utf8'));
    if(Number.isSafeInteger(prev.updated)&&Array.isArray(prev.windows)&&prev.windows.length>0){
      last={updated:prev.updated,resets:Number.isSafeInteger(prev.resets?.count)?{
        count:prev.resets.count,expires:Number.isSafeInteger(prev.resets.expires)?prev.resets.expires:null
      }:null,windows:prev.windows.slice(0,2).map(w=>({
        minutes:Number(w.minutes),used:Number(w.used),reset:w.reset==null?null:Number(w.reset)
      }))};
    }
  }catch{}
  async function refresh(){
    try{
      last=await readLimits();failed=false;
      writeFileSync(cache+'.tmp',JSON.stringify(last),{mode:0o600});
      renameSync(cache+'.tmp',cache);
    }catch{failed=true;}
    setTimeout(refresh,300000);
  }
  refresh();
  let daily='-1',agendaDay=-1;
  function loadAgenda(){
    const day=Math.floor((Date.now()+28800000)/86400000);
    const child=spawn(process.execPath,['--max-old-space-size=160','agenda.mjs'],{stdio:['ignore','pipe','ignore'],timeout:30000});
    let data='';
    child.stdout.setEncoding('utf8');
    child.stdout.on('data',s=>{if(data.length<260000)data+=s;});
    child.on('error',()=>{daily='-2';});
    child.on('close',code=>{
      daily=code===0&&data&&Buffer.byteLength(data)<260000?data:'-2';
      agendaDay=day;
      setTimeout(loadAgenda,daily==='-1'?30000:120000);
    });
  }
  loadAgenda();
  createServer({cert:readFileSync('/run/ink/cert.pem'),key:readFileSync('/run/ink/key.pem'),minVersion:'TLSv1.2'},(req,res)=>{
    res.setHeader('Cache-Control','no-store');
    res.setHeader('Content-Type','application/json');
    const key=createHash('sha256').update(req.headers['x-panel-key']||'').digest();
    if(key.length!==token.length||!timingSafeEqual(key,token))return res.writeHead(403).end('{}');
    if(req.method!=='GET'||req.url!=='/api/codex')return res.writeHead(404).end('{}');
    const v6=req.headers.accept==='text/x-inkpanel-v6';
    const v5=v6||req.headers.accept==='text/x-inkpanel-v5';
    const v4=v5||req.headers.accept==='text/x-inkpanel-v4';
    const v3=v4||req.headers.accept==='text/x-inkpanel-v3';
    const nas=snapshot;
    const weatherStale=weatherFailed||!weather||Date.now()/1000-weather.at>2400;
    let fields=[nas.cpu,nas.ram,nas.volume,nas.freeGiB,nas.uptime].map(x=>Number.isFinite(x)?x:-1).join(' ');
    if(v4&&weather)fields+=' | '+[weather.at,weather.temp,weather.humidity,weather.code,weather.low,weather.high,+weatherStale].join(' ');
    if(v4&&weather?.days&&Date.now()/1000-weather.at<86400){
      const today=Math.floor((Date.now()/1000+28800)/86400);
      const future=weather.days.filter(day=>day[0]>today).slice(0,3);
      if(future.length===3)fields+=' | '+future.flat().join(' ');
    }
    if(v4)fields+=' # '+quotes.flat().join(' ');
    if(v5){
      const all=agendaDay===Math.floor((Date.now()+28800000)/86400000)?daily:'-3';
      fields+='\n'+(v6?all:all.split('\n',3).map(line=>Array.from(line).slice(0,48).join('')).join('\n'));
    }
    if(!last&&v3){res.setHeader('Content-Type','text/plain');return res.end('0 1 | '+fields+'\n');}
    if(!last)return res.writeHead(503).end('{"stale":true}');
    const stale=failed||Date.now()/1000-last.updated>660;
    const v2=req.headers.accept==='text/x-inkpanel-v2';
    if(v3||v2||req.headers.accept==='text/plain'){
      res.setHeader('Content-Type','text/plain');
      const extra=(v2||v3)?[last.resets?.count??-1,last.resets?.expires??0]:[];
      if(v3)extra.push('|',fields);
      res.end([last.updated,Number(stale),...last.windows.flatMap(w=>[w.minutes,Math.round(w.used),w.reset??0]),...extra].join(' ')+'\n');
    }else res.end(JSON.stringify({...last,stale,nas,weather,weatherStale}));
  }).listen(8765,'0.0.0.0');
}

