/* node --test tools/apps_web/ft8_desk_test.js
 * SPDX-License-Identifier: LGPL-2.1-or-later */
"use strict";
const test = require("node:test");
const assert = require("node:assert/strict");
const D = require("../../webserver/src/x6100_webserver/static/js/ft8_desk.js");

test("exact display retains half kHz and custom dials", () => {
  assert.deepEqual([14074000,7047500,1840000,7074321,null].map(D.mhz), ["14.074","7.0475","1.840","7.074321","—"]);
});
test("FT4, FT8 and FT2 use their own type, sorted, without duplicates", () => {
  const list = [ {freq:14074000,type:0},{freq:7074000,type:0},{freq:7074000,type:0},{freq:7047500,type:1},
    {freq:7051000,type:5},{freq:7078000,type:2},{freq:"7074001",type:0},{freq:0,type:0},{freq:NaN,type:0},null ];
  assert.deepEqual([0,1,2,3].map(p=>D.presets(list,p).map(e=>e.hz)), [[7047500],[7074000,14074000],[7051000],[]]);
  assert.deepEqual(D.presets(null,1),[]);
});
test("route from a custom dial includes every intermediate preset, even within the same band",()=>{
  const list = [7074000,10136000,14074000,14091000,18100000].map(hz=>({hz}));
  assert.deepEqual(D.path(list,14090000,7074000),[14074000,10136000,7074000]);
  assert.deepEqual(D.path(list,10136000,18100000),[14074000,14091000,18100000]);
  assert.deepEqual(D.path(list,7074000,999999),[]);
});
test("forecast ignores injected, invalid and unknown data",()=>{
  const d = D.forecast("fetched|1800000000\r\nband|80m-40m|day|Good\r\nband|80m-40m|night|Fair\nband|17m-15m|night|Poor\n"+
    "band|12m-10m|day|<b>test</b>\nsfi|142\nssn|112\nk|0\na|-1\nband|unknown|day|Good");
  assert.deepEqual(d.ratings,[["Good","Fair"],[null,null],[null,"Poor"],[null,null]]);
  assert.equal(d.sfi,142); assert.equal(d.k,0); assert.equal(d.a,undefined);
  assert.equal(D.age(d,1800000000000+7199999).old,false);
  assert.equal(D.age(d,1800000000000+7200000).old,true);
  assert.equal(D.age(d,1790000000000).old,true);
  assert.equal(D.age(D.forecast(""),Date.now()).old,true);
});
test("5-minute statistics ignore TX, count distinct CQ callers and expire samples",()=>{
  const a=D.activity();
  [0,1,2,3,4,5].forEach(t=>a.add({c:"ABC",t,snr:-5,d:1700},100));
  a.add({c:"XYZ",t:3,snr:1,d:2000},200);a.add({c:"ABC",t:3,snr:-20,d:1500},210);
  a.add({c:"H",t:2,snr:NaN,d:5000},210);
  const x = a.read(1000);
  assert.deepEqual([x.decodes,x.calls,x.cqs,x.median,x.far.call],[5,2,2,-5,"XYZ"]);
  assert.equal(a.read(300101).median,-9.5);assert.equal(a.read(300210).calls,0);
  a.add({c:"XYZ",t:3,snr:1,d:2000},301000);a.clear();assert.equal(a.read(301002).far,null);
});
test("measured output, last TX and reset never substitute a set point",()=>{
  const m = D.meter();
  assert.equal(m.read(0).fresh,false);
  m.frame("m","-96.3",1); assert.equal(m.read(1).db,-96.3);
  m.key(true);assert.equal(m.read(2).sample,null);
  m.frame("t","0.0 0.00 0.0",3);assert.equal(m.read(3).sample.swr,null);
  m.frame("t","4.8 1.37 2.1",4);
  assert.deepEqual(m.read(4).sample,{watts:4.8,swr:1.37});
  m.frame("t","0.0 0.00 0.0",5);m.frame("m","-102",6);
  assert.equal(m.read(7).last,true);assert.equal(m.read(7).sample.watts,4.8);
  m.key(true);assert.equal(m.read(8).sample,null);
  m.frame("t","2 1.2 0",9);m.forget();assert.equal(m.read(10).sample,null);
  m.reset();assert.equal(m.read(11).fresh,false);
});
test("invalid meter streams cannot refresh the watchdog",()=>{
  const m=D.meter();
  m.frame("t","2 1.4 3",10);
  for (const bad of ["2 1","2 1.2 xyz","Infinity 1.4 2",""]) assert.equal(m.frame("t",bad,1750),false);
  assert.equal(m.read(1811).fresh,false);assert.equal(m.read(1811).sample,null);
});
test("interlocks distinguish idle arming from queued or automatic TX",()=>{
  const s={app:"FT8"},f={open:1,proto:1,tx:1};
  assert.equal(D.blocked(s,f,true,false),"");
  for (const bad of [{next:"CQ"},{sending:1},{cq:1},{auto:1},{open:0},{hound:1},{qso:1},{proto:0}])
    assert.ok(D.blocked(s,{...f,...bad},true,false));
  assert.ok(D.blocked(s,f,false,false));assert.ok(D.blocked(s,f,true,true));
  assert.ok(D.blocked({...s,tx:1},f,true,false));assert.ok(D.blocked({...s,tune:1},f,true,false));
});
function rig(accept=true) {
  const frames=[],reports=[],c={proto:1,hz:14,reason:""};
  const n=D.navigator({check:()=>c,act:k=>{frames.push(k);return accept;},report:m=>reports.push(m)});
  return {n,c,frames,reports};
}
test("one FT8 band command per confirmed step and a settling interval",()=>{
  const {n,c,frames}=rig(); n.start([10,7],-1,0);n.start([18],1,2);n.tick(999);
  assert.deepEqual(frames,["ft8 banddown"]);
  c.hz=10;n.tick(1100);n.tick(1649);assert.equal(frames.length,1);
  n.tick(1650);assert.deepEqual(frames,["ft8 banddown","ft8 banddown"]);c.hz=7;n.tick(1800);assert.equal(n.busy(),false);
});
test("no retries on unexpected dial, refusal, control loss, timeout or protocol change",()=>{
  for (const change of [{hz:18},{hz:7},{reason:"offline"},{proto:0},{}]) {
    const {n,c,frames}=rig();n.start([10,7],-1,0);
    Object.assign(c,change);n.tick(1);n.tick(4000);
    assert.equal(n.busy(),false);assert.equal(frames.length,1);
  }
  const {n,frames}=rig(false);n.start([18,21],1,0);
  assert.equal(n.busy(),false);assert.deepEqual(frames,["ft8 bandup"]);
});
test("visibility change, delayed tasks and disconnect discard queued steps",()=>{
  for(const action of ["cancel","sleep","tx"]){
    const {n,c,frames}=rig();n.start([18,21],1,100);c.hz=18;n.tick(150);
    if(action==="cancel") n.cancel();
    if(action==="tx")c.reason="TX";
    n.tick(action==="sleep"?9000:950);
    assert.equal(n.busy(),false);assert.deepEqual(frames,["ft8 bandup"]);
  }
});


test("last TX power and SWR can peak at different instants", () => {
  const meter = D.meter();
  ["6.0 1.36 0","7.0 1.08 0","6.7 1.13 0","0 8.0 0"].forEach((row,i) =>
    assert.ok(meter.frame("t", row, 100+i)));
  meter.frame("m", "-89", 105);
  const last = meter.read(110);
  assert.equal(last.peak.watts, 7);
  assert.equal(last.sample.watts, 6.7);
  assert.deepEqual(last.swrStats, {peak:1.36, median:1.13, count:3});
  assert.equal(meter.read(2200).swrStats, null);
});

test("finished means logged this UTC day, including records without QSL", () => {
  const today = "20260605";
  const record = {call:"w1abc", mode:"FT8", qso_date:today, time_on:"000001", band:"20M"};
  const parse = row => D.loggedContact({...record, ...row}, today, () => "");
  assert.equal(parse({}).call, "W1ABC");
  assert.equal(parse({}).when, "00:00:01 UTC");
  assert.equal(parse({qso_date:"20260604", time_on:"235959", qsl_rcvd:"Y"}), null);
  assert.equal(parse({qso_date:"20260606"}), null);
  assert.equal(parse({mode:"MFSK", submode:"FT4", time_on:"1215"}).mode, "FT4");
  assert.equal(parse({time_on:"240000"}), null);
  assert.equal(parse({mode:"CW"}), null);
  const live = parse({call:"W1ABC/P", time_on:"000003"});
  assert.ok(D.sameContact(live, parse({})));
  assert.ok(!D.sameContact(live, parse({time_on:"002000"})));
  assert.ok(!D.sameContact(live, parse({band:"40M"})));
  assert.ok(!D.sameContact(live, parse({mode:"FT2"})));
});

test("a delayed save is seen once even if the first frame arrives six seconds late", () => {
  const watch = D.logWatcher();
  const f = {open:1, proto:1, qso:1, logged:"", logged_s:-1};
  assert.equal(watch(f,0).live,false);
  Object.assign(f,{qso:0, logged:"DL1ABC", logged_s:6});
  assert.deepEqual(watch(f,8000),{live:true,changed:true,ended:true});
  for (let i=0;i<15;i++) {
    f.logged_s=6+i;
    assert.deepEqual(watch(f,8000+1000*i),{live:false,changed:false,ended:false});
  }
  f.logged_s=1;
  assert.ok(watch(f,23500).live);
  assert.ok(!watch(f,23800).changed);
  f.logged_s=8;
  assert.ok(watch(f,75000).live);
});

test("stale snapshots, mode changes and a cancelled exchange cannot add QSOs", () => {
  const watch=D.logWatcher();
  const f={open:1,proto:1,qso:1,logged:"W1XYZ",logged_s:55};
  assert.deepEqual(watch(f,1000),{live:false,changed:true,ended:false});
  Object.assign(f,{qso:0,logged_s:56});
  assert.deepEqual(watch(f,2000),{live:false,changed:false,ended:true});
  f.proto=0;
  assert.deepEqual(watch(f,3000),{live:false,changed:false,ended:false});
  f.logged="W2ABC";
  f.logged_s=undefined;
  assert.deepEqual(watch(f,4000),{live:false,changed:true,ended:false});
  f.logged_s=86400;
  assert.equal(watch(f,5000).live,false);
});

test("report thresholds, CQ, worked and signed SNR", () => {
  assert.deepEqual([-16,-15,-6,-5,0,15].map(D.signalGrade),
    ["weak", "medium", "medium", "good", "good", "good"]);
  const rules = {worked:true, cq:true, limit:true, floor:-15};
  assert.ok(D.matches(rules, false, true, -15));
  assert.ok(!D.matches(rules, false, true, -16));
  assert.ok(!D.matches(rules, false, false, 10));
  assert.ok(!D.matches(rules, true, true, 10));
  assert.ok(!D.matches(rules, false, true, NaN));
  assert.ok(D.matches({}, true, false, -20));
  assert.equal(D.baseCall("W1ABC/P"), "W1ABC");
});

test("a tune requires a complete idle snapshot before and after enabling ATU", () => {
  const s = {tx:0, tune:0, freq:14074000, mode:3, atu:0};
  const f = {open:1, proto:1, tx:0, auto:0, cq:0, sending:0, nocall:0, next:""};
  assert.ok(D.tuneState(s, f));
  assert.ok(D.tuneState({...s, atu:1}, f));
  for (const edit of [{tx:1}, {tune:1}, {atu:null}, {freq:-1}, {mode:undefined}])
    assert.ok(!D.tuneState({...s, ...edit}, f));
  for (const edit of [{auto:1}, {tx:1}, {cq:1}, {sending:1}, {open:0}, {next:"CQ"}, {nocall:1}, {tx:null}, {proto:4}])
    assert.ok(!D.tuneState(s, {...f, ...edit}));
});

test("age follows the bulletin even when today's file was just saved",()=>{
  const now=Date.UTC(2026,11,26,12), data=D.forecast("updated|14 Dec 2026 0058 GMT\nfetched|"+now/1000);
  assert.equal(D.forecastTime(data), Date.UTC(2026,11,14,0,58));
  assert.deepEqual(D.age(data,now),{old:true,label:"12 d ago"});
  assert.equal(D.forecastTime({...data,updated:"31 Feb 2026 0058 GMT"}),now);
  assert.equal(D.age({...data,updated:"27 Dec 2026 00:01 UTC"},now).label,"Age unknown");
});

test("shared conditions include the native cooldown and numeric radio ratings",()=>{
  const c={busy:0, failed:0, wait:123, fetched:1798261000, updated:"14 Dec 2026 0058 GMT",
           sfi:105, ssn:41, a:2, k:2, bands:[[1,2],[2,2],[1,1],[0,-1]]};
  const frame=D.conditionsFrame(c);
  assert.equal(frame.wait,123);
  assert.equal(frame.data.fetched,c.fetched*1000);
  assert.equal(frame.data.k,2);
  assert.deepEqual(frame.data.ratings,[["Fair","Good"],["Good","Good"],["Fair","Fair"],["Poor",null]]);
  for(const bad of [{bands:[]},{bands:[[0,1],[0,2],[0,3],[0,1]]},{wait:-1},{wait:301},{busy:"1"},{failed:null}])
    assert.equal(D.conditionsFrame({...c,...bad}),null);
  const empty=D.conditionsFrame({...c,bands:Array(4).fill([-1,-1]),sfi:-1,k:-1,fetched:0,failed:1});
  assert.equal(empty.data,null);
  assert.equal(empty.failed,true);
});

test("the pending message and radio send count are separate",()=>{
  const m={open:1,tx:1,rep:3,next:"CQ_DX W1ABC FN31",maxrep:10};
  assert.deepEqual(D.RETRIES,[3,4,5,6,8,10,12,15]);
  assert.deepEqual(D.queueInfo(m),{message:"CQ DX W1ABC FN31",count:1,left:3,detail:"3 left"});
  assert.equal(D.queueInfo({...m,sending:1}).detail,"2 more");
  assert.equal(D.queueInfo({...m,sending:1,rep:1,next:"W1ABC W1XYZ 73"}).detail,"Final TX");
  assert.equal(D.queueInfo({...m,sending:0,rep:2}).left,2);
  assert.equal(D.queueInfo({...m,rep:-1,hound:1}).detail,"Hound");
  assert.equal(D.queueInfo({...m,rep:-1}).detail,"Unlimited");
  for (const change of [{tx:0},{rep:null},{rep:0},{rep:"9"},{nocall:1}]) {
    const q=D.queueInfo({...m,...change});assert.equal(q.left,null);assert.equal(q.count,1);
  }
  for(const f of [null,{...m,open:0},{...m,next:""}]) assert.equal(D.queueInfo(f).count,0);
});

test("daily ADIF uses saved IDs across bands, activations and modes, independent of filters",()=>{
  const day="20261226", one={file:"20261226.adi",id:"0123456789ab",qso_date:day,time_on:"000000",
    call:"W1ABC",mode:"FT8",band:"40M"};
  const two={...one,file:"POTA-123.adi",id:"bbbbbbbbbbbb",time_on:"235959",band:"20M"};
  const three={...one,id:"333333333333",mode:"MFSK",submode:"FT4"};
  const four={...one,id:"444444444444",mode:"SSB"};
  const rows=[one,two,three,four,{...two,qso_date:"20261225",id:"aaaaaaaaaaaa"},
    {...one,qso_date:"20261227",id:"cccccccccccc"},null];
  const refs=mode=>D.adifSelection(rows,day,mode,()=>"");
  assert.deepEqual(refs("FT8"),["20261226.adi:0123456789ab","POTA-123.adi:bbbbbbbbbbbb"]);
  assert.deepEqual(refs("FT4"),["20261226.adi:333333333333"]);
  assert.equal(refs("").length,4);
  assert.deepEqual(refs("FT2"),[]);
  for (const bad of [{id:undefined},{id:"123"},{file:"a.adi,extra.adi"},{file:"../daily.adi"}])
    assert.equal(D.adifSelection([{...one,...bad}],day,"FT8",()=>""),null);
});

test("use the radio's digital power ceiling within the hardware range", () => {
  assert.equal(D.powerLimit(100, 85), 85);
  assert.equal(D.powerLimit(50, 70), 50);
  assert.equal(D.powerLimit(100), 70);
  assert.equal(D.powerLimit(50), 50);
  for (const invalid of [0, -1, null, NaN, 1.5, "70"]) {
    assert.equal(D.powerLimit(100, invalid), null);
    assert.equal(D.powerLimit(invalid, 70), null);
  }
});

test("queued messages permit power changes in RX without unlocking band or ATU controls", () => {
  for (const [proto, app] of D.PROTOS.entries()) {
    const s = {app, pwr: 5, tx: 0, tune: 0};
    const f = {open: 1, proto, tx: 1, next: "CQ W1ABC FN31", sending: 0, digmax: 70};
    const legacy = {...f, digmax: undefined};
    assert.equal(D.canSetPower(s, legacy, true, false, 70), false);
    assert.equal(D.canSetPower(s, {...legacy, next: "", tx: 0}, true, false, 70), true);
    assert.equal(D.canSetPower(s, f, true, false, 70), true);
    assert.match(D.blocked(s, f, true, false, "options"), /ATU/);
    assert.match(D.blocked(s, f, true, false, "choose"), /bands/);
    for (const bad of [{tx: 1}, {tune: 1}, {app: "CW"}, {pwr: NaN}])
      assert.equal(D.canSetPower({...s, ...bad}, f, true, false, 70), false);
    for (const bad of [{sending: 1}, {open: 0}, {proto: 9}])
      assert.equal(D.canSetPower(s, {...f, ...bad}, true, false, 70), false);
    assert.equal(D.canSetPower(s, f, false, false, 70), false);
    assert.equal(D.canSetPower(s, f, true, true, 70), false);
    assert.equal(D.canSetPower(s, f, true, false, null), false);
  }
});
