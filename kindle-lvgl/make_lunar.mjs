import fs from 'node:fs';
const f=new Intl.DateTimeFormat('zh-CN-u-ca-chinese',{timeZone:'Asia/Shanghai',month:'long',day:'numeric'});
let rows=[],chars=new Set();
for(let i=20000;i<=24900;i++){
 const {month,day}=Object.fromEntries(f.formatToParts(new Date(i*86400000)).map(o=>[o.type,o.value]));
 if(day==='1'){rows.push('{'+i+',"'+month+'"}');for(let c of month)chars.add(c)}
}
console.log([...chars].join(''));
fs.writeFileSync('lunar.h','static const struct {int day;const char *name;} months[]={'+rows.join(',')+'};\n');
