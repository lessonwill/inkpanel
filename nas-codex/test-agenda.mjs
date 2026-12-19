import {agenda} from './agenda.mjs';
import assert from 'node:assert/strict';
const test=events=>agenda(['BEGIN:VCALENDAR','VERSION:2.0',...events.map((s,i)=>'BEGIN:VEVENT\nUID:'+i+'\n'+s+'\nEND:VEVENT'),'END:VCALENDAR'].join('\n').replaceAll('\n','\r\n'), Date.parse('2026-12-15T08:00:00Z'));
const events=['DTSTART;VALUE=DATE:20261215\nDTEND;VALUE=DATE:20261216\nSUMMARY:全天事项','DTSTART:20261214T100000Z\nDTEND:20261214T110000Z\nRRULE:FREQ=DAILY\nSUMMARY:会议','DTSTART:20261215T020000Z\nDTEND:20261215T030000Z\nSUMMARY:已结束','DTSTART:20261215T160000Z\nSUMMARY:明天','DTSTART:20261215T081000Z\nSTATUS:CANCELLED\nSUMMARY:取消'];
assert.equal(test(events),'2\n全天   全天事项\n18:00   会议');
assert.equal(test([]),'0');
assert.equal(test(['DTSTART:20261214T150000Z\nDTEND:20261215T090000Z\nSUMMARY:跨日任务']),'1\n跨日   跨日任务');
console.log('agenda tests OK')
const longTitle='日程'.repeat(80);
const many=test(Array.from({length:36},(_,i)=>'DTSTART:20261215T101000Z\nSUMMARY:'+longTitle+i));
assert.equal(many.split('\n').length,37);
assert(many.endsWith(longTitle+'35'));
