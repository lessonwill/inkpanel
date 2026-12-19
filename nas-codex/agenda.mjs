import ICAL from './ical.mjs';
import {readFileSync} from 'node:fs';
import {pathToFileURL} from 'node:url';
export function agenda(raw, now=Date.now()){
 const root=new ICAL.Component(ICAL.parse(raw));
 if(root.name!=='vcalendar')throw Error();
 for(const zone of root.getAllSubcomponents('vtimezone'))ICAL.TimezoneService.register(zone);
 const events=root.getAllSubcomponents('vevent').map(c=>new ICAL.Event(c));
 const exceptions=new Map(), items=[];
 for(const e of events)if(e.isRecurrenceException()){
   if(!exceptions.has(e.uid))exceptions.set(e.uid,[]);
   exceptions.get(e.uid).push(e);
 }
 const start=Math.floor((now+28800000)/86400000)*86400000-28800000,end=start+86400000;
 const stamp=t=>t.toUnixTime()*1000-(t.isDate||t.zone.tzid==='floating'?28800000:0);
 const cancelled=e=>e.component.getFirstPropertyValue('status')==='CANCELLED';
 function add(e,a,b){
   if(cancelled(e)||!a||!b)return;
   const t=stamp(a),stop=stamp(b);
   if(t>=end||Math.max(stop,t+60000)<=now)return;
   const title=Array.from((e.summary||'未命名日程').replace(/[\x00-\x1f\x7f]/g,' ').trim()||'未命名日程').join('');
   const when=a.isDate?'全天':t<start?'跨日':new Date(t+28800000).toISOString().slice(11,16);
   items.push([a.isDate?start-1:t,when+'   '+title]);
 }
 for(const e of events){
   if(cancelled(e)||e.isRecurrenceException()||!e.startDate)continue;
   if(!e.isRecurring()){add(e,e.startDate,e.endDate);continue;}
   const changes=exceptions.get(e.uid)||[],skip=new Set(changes.map(x=>x.recurrenceId.toString()));
   for(const x of changes)add(x,x.startDate,x.endDate);
   const it=e.iterator();
   for(let n=0;n<100000;n++){
     const t=it.next();if(!t||stamp(t)>=end)break;
     if(skip.has(t.toString()))continue;
     const x=e.getOccurrenceDetails(t);add(x.item,x.startDate,x.endDate);
   }
 }
 items.sort((a,b)=>a[0]-b[0]);
 return [String(items.length),...items.map(x=>x[1])].join('\n');
}
if(process.argv[1]&&import.meta.url===pathToFileURL(process.argv[1]).href){
 try{
   const url=readFileSync(process.env.CODEX_HOME+'/calendar.url','utf8').trim();
   if(!/^https:\/\/calendar\.google\.com\/calendar\/ical\/[^/?#\s]+\/private-[a-zA-Z0-9_-]+\/basic\.ics$/.test(url))throw Error();
   const r=await fetch(url,{redirect:'error',signal:AbortSignal.timeout(18000)});
   if(!r.ok)throw Error();
   let size=0;const chunks=[];
   for await(const buf of r.body){size+=buf.length;if(size>16000000)throw Error();chunks.push(buf)}
   process.stdout.write(agenda(Buffer.concat(chunks).toString('utf8')));
 }catch(e){process.stdout.write(e.code==='ENOENT'?'-1':'-2');}
}
