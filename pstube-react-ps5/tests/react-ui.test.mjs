import assert from 'node:assert/strict';
import fs from 'node:fs';
import vm from 'node:vm';
import {performance} from 'node:perf_hooks';
const source=fs.readFileSync(new URL('../build/release-2.3.0/ui.js',import.meta.url),'utf8');
const base={menuItems:[0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16],count:1000,shorts:false,
  shelves:[],channelCount:0,channelList:false,selected:0,vertical:0,expand:0,menu:0,sidebar:false,
  channelCursor:0,channelOffset:0,channelFocus:false,settings:false,group:-1,setting:0,options:[]};
let scene=[],commits=0;
const context={commitPStubeScene:ops=>{scene=Array.from(ops,row=>Array.from(row));commits++;},console};
vm.runInNewContext(source,context);
function render(delta){context.renderPStube({...base,...delta});assert.ok(commits);return scene;}
const images=()=>scene.filter(row=>row[0]===5);
const labels=()=>scene.filter(row=>row[0]===2).map(row=>row[9]);
render({});assert.equal(images()[0][6],0);assert.equal(images()[3][6],3);
for(const field of ['@byline','@publication','@ratings'])assert.ok(labels().includes(field));
assert.ok(images()[3][1]+images()[3][3]<=1920);assert.ok(images().length<=12);
// The focused card is fully visible and centered between clipped neighboring rows.
for(const expand of [0,0.5,1]){
  for(const layout of [{},{shelves:[[0,20,0],[20,20,0],[40,20,0]]},{channelList:true,channelCount:100},{shorts:true}]){
    const cols=layout.shelves?20:layout.shorts?5:layout.channelList?3:4;
    render({...layout,expand,vertical:1,selected:cols});
    const clip=scene.find(r=>r[0]===4);
    const footer=scene.find(r=>r[0]===1 && r[4]===1 && r[2]>900);
    assert.ok(clip[2]+clip[4]<footer[2]);
    assert.equal(new Set(images().map(r=>r[2])).size,3);
    const focused=images().find(r=>r[6]===cols);
    const infoHeight=layout.shelves?100:133;
    assert.ok(Math.abs(focused[2]+(focused[4]+infoHeight)/2-567)<1);
    const rows=images();
    assert.ok(rows[0][2]<clip[2] && rows.at(-1)[2]<clip[2]+clip[4]);
    assert.ok(rows.at(-1)[2]+rows.at(-1)[4]+infoHeight>clip[2]+clip[4]);
    render({...layout,expand,vertical:0,selected:0});
    assert.equal(images()[0][2],layout.shelves?192:144);
  }
}
render({selected:999,vertical:249});assert.ok(images().some(r=>r[6]===999));
render({shorts:true});assert.equal(images()[4][6],4);assert.ok(Math.abs(images()[0][4]/images()[0][3]-16/9)<0.01);
render({channelCount:500,channelList:true,channelFocus:true,channelOffset:490,channelCursor:496});
assert.ok(scene.filter(r=>r[0]===7).length<12);assert.ok(scene.some(r=>r[0]===7&&r[6]===496));
render({shelves:[[0,200,190],[200,10,0],[210,700,0]],selected:192});assert.ok(images().some(r=>r[6]===192));assert.ok(images().length<20);
const collapsed=images()[1][1];render({shelves:[[0,200,190]],selected:192,expand:0.6});
assert.notEqual(images()[1][1],collapsed);assert.ok(labels().includes('@menu'));
render({sidebar:true,expand:1,menu:16});
const rail=scene.filter(r=>r[0]===2&&r[9]==='@menu');
assert.equal(rail.length,17);
assert.equal(rail.at(-1)[6],16);
assert.ok(rail.at(-2)[2]+46<rail.at(-1)[2] && rail.at(-1)[2]+30<1080);
assert.ok(labels().includes('♥'));
for(const expand of [0,0.5,1]){
  render({sidebar:expand===1,expand,menu:16});
  const version=scene.find(r=>r[9]==='@version');
  const button=scene.find(r=>r[0]===1 && r[1]===16 && r[2]>980);
  assert.ok(version && button && version[2]>button[2]+button[4]);
  assert.equal(version[3],Math.round(100+205*expand));
  assert.ok(version[2]+version[5]<=1064);
}
for(const expand of [0,.25,.75,1]){
  render({expand,sidebar:expand===1});
  const clock=scene.find(r=>r[0]===9);
  if(expand===0)assert.equal(clock,undefined);
  else {assert.ok(clock[1]>1450);assert.equal(clock[2],Math.round(118*expand-98));}
}
render({settings:true});assert.ok(labels().includes('Playback'));assert.ok(labels().includes('Network'));assert.equal(images().length,0);
render({settings:true,group:0,setting:1,options:['Resolution','Video buffer: Medium','Back']});assert.ok(labels().includes('Video buffer: Medium'));assert.ok(!labels().includes('DeArrow'));
render({settings:true,group:-1});
assert.deepEqual(labels().filter(x=>['Playback','SponsorBlock','DeArrow','Accounts','Network','Storage','Diagnostics'].includes(x)),
  ['Playback','SponsorBlock','DeArrow','Accounts','Network','Storage']);
const mixed=[[0,12,0,false],[12,16,10,true],[28,20,0,false]];
render({shelves:mixed,selected:25,vertical:1});
const short=images().find(r=>r[6]===25);
assert.ok(short && Math.abs(short[3]/short[4]-9/16)<.004);
assert.ok(Math.abs(short[2]+(short[4]+100)/2-567)<1 && short[1]>=0 && short[1]+short[3]<=1920);
for(const r of images().filter(r=>r[6]<12 || r[6]>=28))assert.ok(Math.abs(r[3]/r[4]-16/9)<.01);
render({count:0});assert.ok(labels().includes('@empty'));assert.equal(images().length,0);
const search={keyboard:true,historyRows:9,historyCount:32,historyFirst:23,historyIndex:31,sheet:0};
render(search);
assert.ok(labels().includes('@query'));assert.equal(images().length,0);
assert.equal(scene.filter(row=>row[0]===8).length,0);
assert.deepEqual(scene.filter(row=>row[9]==='@recentSearch').map(row=>row[6]),[23,24,25,26,27,28,29,30,31]);
const field=scene.find(row=>row[0]===1&&row[2]===72);
assert.equal(field[1]+field[3]/2,960);
const sheetY=progress=>{render({...search,sheet:progress});return scene.find(row=>row[0]===8)[2];};
assert.ok(sheetY(0.25)>sheetY(0.75));assert.ok(sheetY(1)>540);
render({...search,historyCount:0,historyFirst:0,historyIndex:-1});
assert.ok(labels().includes('Your recent searches will appear here.'));
// Repeated ranges previously leaked detached card geometry as shelves scrolled.
const overlapping=Array.from({length:40},()=>[0,8,0]);
for(let tick=0;tick<720;tick++){
  render({shelves:overlapping,vertical:(tick%180)/8,expand:(tick%12)/12});
  assert.ok(images().length<=24);
  assert.ok(scene.length<240);
}
const before=performance.now();for(let i=0;i<120;i++)render({selected:i+4,vertical:i*.25});
console.log('PASS: shelves, grids, portrait cards, focus, long lists, settings, empty states and 120 animated layouts ('+Math.round(performance.now()-before)+' ms on this host)');
