/* FT8 web desk. All values come from the panel stream or the radio's own files.
 * No browser or socket needed by the host tests.
 * SPDX-License-Identifier: LGPL-2.1-or-later */
const Ft8Desk = (function() {
  "use strict";
  const PROTOS = ["FT4", "FT8", "FT2"];
  const TYPES = [1, 0, 5];  // ftx_protocol_t -> digital_modes.type (FT4, FT8, FT2)
  const GROUPS = ["80m-40m", "30m-20m", "17m-15m", "12m-10m"];
  const GROUP_BANDS = [[80, 40], [30, 20], [17, 15], [12, 10]];
  const FRESH = 1800, WINDOW = 300000;
  function mhz(hz) {
    return Number.isInteger(hz) ? (hz / 1e6).toFixed(6).replace(/(\.\d{3}\d*?)0+$/, "$1") : "—";
  }
  function presets(rows, proto) {
    if (!Array.isArray(rows) || TYPES[proto] === undefined) return [];
    const seen = new Set(), list = [];
    rows.forEach(function(r) {
      if (!r || r.type !== TYPES[proto] || !Number.isSafeInteger(r.freq) || r.freq <= 0 ||
          r.freq > 2147483647 || seen.has(r.freq)) return;
      seen.add(r.freq);
      list.push({hz:r.freq, label:String(r.label || "")});
    });
    return list.sort(function(a,b) { return a.hz - b.hz; });
  }
  // DigitalModesTable uses strict > and <. Include intermediate presets even on the same band.
  function path(list, from, to) {
    if (!Number.isInteger(from) || !list.some(p => p.hz === to)) return [];
    const route = list.map(p => p.hz);
    return from < to ? route.filter(f => f > from && f <= to) : route.reverse().filter(f => f < from && f >= to);
  }
  function forecast(raw) {
    const data = {ratings:GROUPS.map(() => [null,null]), fetched:null, updated:""};
    const words = {good:"Good", fair:"Fair", poor:"Poor"};
    for (const line of String(raw).slice(0,4096).split(/\r?\n/)) {
      const [k,v,when,value] = line.split("|").map(x => x.trim());
      if (!v) continue;
      if (k === "band") {
        const i = GROUPS.indexOf(v), j = ["day","night"].indexOf(when);
        if (i >= 0 && j >= 0 && /^(good|fair|poor)$/i.test(value)) data.ratings[i][j] = words[value.toLowerCase()];
      } else if (k === "fetched" && /^\d{9,11}$/.test(v)) data.fetched = Number(v) * 1000;
      else if (k === "updated") data.updated = v.slice(0,32);
      else if (["sfi","ssn","a","k"].includes(k) && /^\d{1,4}$/.test(v)) data[k] = Number(v);
    }
    return data;
  }
  // A fresh file can still contain an old HamQSL bulletin. Preserve the radio
  // fetch time as a fallback for older formats with no usable publication date.
  function forecastTime(d) {
    if (!d) return 0;
    const m=/^(\d{1,2}) ([A-Za-z]{3}) (\d{4}) (\d\d):?(\d\d) (?:GMT|UTC)$/.exec(d.updated || "");
    if (m) {
      const month="jan feb mar apr may jun jul aug sep oct nov dec".split(" ").indexOf(m[2].toLowerCase());
      if (month>=0 && +m[3]>=2020 && +m[4]<24 && +m[5]<60) {
        const utc=Date.UTC(+m[3],month,+m[1],+m[4],+m[5]);
        if (new Date(utc).getUTCDate()===+m[1]) return utc;
      }
    }
    return d.fetched || 0;
  }
  // Ratings use the radio's COND_UNKNOWN, COND_POOR, COND_FAIR and COND_GOOD enum.
  function conditionsFrame(frame) {
    if (!frame || ![0,1].includes(frame.busy) || ![0,1].includes(frame.failed) ||
        !Number.isInteger(frame.wait) || frame.wait<0 || frame.wait>300 ||
        !Array.isArray(frame.bands) || frame.bands.length!==GROUPS.length ||
        !frame.bands.every(p=>Array.isArray(p) && p.length===2 && p.every(v=>[-1,0,1,2].includes(v)))) return null;
    const ratings=frame.bands.map(pair=>pair.map(v=>["Poor","Fair","Good"][v] || null));
    const data={ratings,updated:typeof frame.updated==="string" ? frame.updated.slice(0,32) : "",
      fetched:Number.isInteger(frame.fetched) && frame.fetched>0 && frame.fetched<1e11 ? frame.fetched*1000 : null};
    for (const k of ["sfi","ssn","a","k"])
      if (Number.isInteger(frame[k]) && frame[k]>=0 && frame[k]<10000) data[k]=frame[k];
    const have=ratings.some(pair=>pair.some(Boolean)) || data.sfi!=null || data.k!=null;
    return {data:have?data:null,busy:!!frame.busy,failed:!!frame.failed,wait:frame.wait};
  }
  const RETRIES=Object.freeze([3,4,5,6,8,10,12,15]);
  // One outgoing message. rep is decremented by the radio after the slot, never by a browser timer.
  function queueInfo(f) {
    const message=f && f.open && typeof f.next==="string" ? f.next.trim().replace(/^CQ_/,"CQ ") : "";
    const count=message?1:0;
    const active=!!(count && f.tx && !f.nocall);
    const limited=active && Number.isInteger(f.rep) && f.rep>0;
    const left=limited ? f.rep-(f.sending?1:0) : null;
    const detail=!count ? "0 queued" : !active ? "TX off" :
      f.rep===-1 && f.hound ? "Hound" : f.rep===-1 ? "Unlimited" :
      left==null ? "" : f.sending ? (left===0?"Final TX":left+" more") : left+" left";
    return {message,count,left,detail};
  }
  function age(d, now) {
    const time=forecastTime(d);
    if (!time || time > now + 60000) return {old:true, label:"Age unknown"};
    const minutes = Math.max(0, Math.floor((now - time)/60000));
    return {old:minutes >= 120, label:minutes < 60 ? minutes + " min ago" :
      minutes < 1440 ? Math.floor(minutes / 60) + " h ago" : Math.floor(minutes / 1440) + " d ago"};
  }
  function activity() {
    // Received here in the past five minutes. Do not mix in replay rows, own TX, notes or other dials.
    const rows = [];
    function add(row, now) {
      if (![2,3,4].includes(row.t) || !Number.isFinite(row.snr)) return;
      rows.push({at:now, snr:row.snr, call:row.c || "", cq:row.t === 3, km:row.d, mi:row.mi});
      if (rows.length > 4096) rows.splice(0, rows.length - 4096);
    }
    function read(now) {
      while (rows.length && (rows[0].at <= now - WINDOW || rows[0].at > now)) rows.shift();
      const calls = new Set(), cqs = new Set(), snrs = [];
      let far = null;
      rows.forEach(function(r) {
        if (r.call && r.call !== "<...>") {
          calls.add(r.call);
          if (r.cq) cqs.add(r.call);
          if (r.km > 0 && (!far || r.km > far.km)) far = r;
        }
        snrs.push(r.snr);
      });
      snrs.sort((a,b) => a - b);
      const n = snrs.length;
      const median = n ? (snrs[(n-1)>>1] + snrs[n>>1]) / 2 : null;
      return {calls:calls.size, cqs:cqs.size, decodes:n, median:median, far:far};
    }
    return {read:read, add:add, clear:function() { rows.length = 0; }};
  }
  function meter() {
    // Measured radio frames only. Keep the display live through key-down and
    // freeze a robust summary at the TX to RX transition, never on a timeout.
    let at=null, keyed=false, sample=null, last=null, db=null, burst=[], peak=null, count=0, standing=null;
    function forget(){last=sample=peak=standing=null;burst=[];count=0;}
    function reset(){forget();at=db=null;keyed=false;}
    function finish(){
      if(!burst.length) return;
      const sorted=burst.slice().sort((a,b)=>a.watts-b.watts), n=sorted.length;
      const watts=(sorted[(n-1)>>1].watts+sorted[n>>1].watts)/2;
      // Compute in hundredths so even-sized samples round correctly in the UI.
      const vs=burst.filter(r=>r.swr!==null).map(r=>Math.round(r.swr*100)).sort((a,b)=>a-b);
      const nValid=vs.length;
      standing=nValid ? {peak:vs[nValid-1]/100,
        median:Math.round((vs[(nValid-1)>>1]+vs[nValid>>1])/2)/100,count:nValid} : null;
      last={watts:Math.round(watts*10)/10}; burst=[];
    }
    function key(on){
      on=!!on;
      if(on===keyed)return;
      if(on)forget();else finish();
      keyed=on; sample=db=null;
    }
    function frame(head,body,now){
      if(head!=="m" && head!=="t")return false;
      const s=body.trim(),v=s.split(/\s+/).map(Number);
      if(!s || v.length!==(head==="t"?3:1) || !v.every(Number.isFinite))return false;
      if(at!==null && (now<at || now-at>FRESH))reset();
      at=now;key(head==="t");
      if(!keyed)db=v[0];
      else{
        const [watts,swr]=v;
        sample=watts>=0?{watts,swr:watts>0 && swr>=1?swr:null}:null;
        if(watts>0){
          if (!peak || watts>peak.watts) peak=sample;
          count++;
          burst.push(sample);
          if(burst.length>4096)burst.shift();
        }
      }
      return true;
    }
    function read(now){
      const fresh=at!==null && now>=at && now-at<=FRESH;
      return {fresh,tx:fresh && keyed,sample:fresh?(keyed?sample:last):null,
        last:fresh && !keyed && !!last,db:fresh && !keyed?db:null,
        peak:fresh?peak:null,count:fresh?count:0,swrStats:fresh && !keyed ? standing : null};
    }
    return {reset,key,frame,read,forget};
  }
  // The digital limit is in tenths of a watt. Older radios only send the scale.
  function powerLimit(scale, digital) {
    if (!Number.isInteger(scale) || scale <= 0) return null;
    if (digital === undefined) return Math.min(scale, 70);
    return Number.isInteger(digital) && digital > 0 ? Math.min(scale, digital) : null;
  }
  function canSetPower(s, f, live, tx, cap) {
    // Older apps only support a generic panel write. Keep their existing queue lock.
    if (f && f.digmax === undefined && blocked(s, f, live, tx)) return false;
    return !!(live && cap && s && f && f.open && !s.tx && !s.tune && !f.sending && !tx &&
      PROTOS[f.proto] && s.app === PROTOS[f.proto] && Number.isFinite(s.pwr) && s.pwr >= 0.1);
  }
  function blocked(s, f, live, tx, panel) {
    if (!live || !s || !f) return "Waiting for live radio data";
    if (!f.open) return "Open the FT8 app on the radio first";
    if (s.tx || s.tune || f.sending || tx) return "The radio is transmitting";
    if (f.cq || f.next || (f.tx && (f.hound || f.auto || f.qso))) {
      const why = f.cq ? "CQ is on." :
        f.next ? (f.tx ? "A message is queued." : "TX is off. A message is still queued.") :
        f.hound ? "Hound TX is armed." : f.qso ? "TX is armed for a QSO." : "Auto reply is armed.";
      const action = f.tx ? "Stop" : "Clear";
      if (panel === "options") return why+" For bands, mode or ATU, tap "+action+".";
      if (panel === "choose") return why+" To change bands, close this panel and tap "+action+".";
      return why+" Tap "+action+" to unlock band changes.";
    }
    if (s.app && s.app !== ["FT4","FT8","FT2"][f.proto]) return "Waiting for the radio mode";
    return "";
  }
  // One FT8 preset command at a time. Never ask for a second until the *radio* confirms the expected dial.
  // tick is driven by the UI. No deferred commands survive a refusal, a stale link or a new connection.
  function navigator(o) {
    let trip = null;
    function cancel(reason) {
      if (!trip) return;
      trip = null;
      if (reason) o.report(reason,true);
    }
    function step(now) {
      const t = trip;
      t.wait = true; t.deadline = now + 3500;
      if (!o.act(t.dir > 0 ? "ft8 bandup" : "ft8 banddown")) { cancel("Band change refused"); return; }
      if (trip) o.report("Switching" + (t.route.length ? " to " + mhz(t.route[t.route.length-1]) + " MHz" : " preset") + "…");
    }
    function tick(now) {
      if (!trip) return;
      const t = trip, c = o.check();
      if (c.reason || c.proto !== t.proto || now < t.start || now > t.deadline) {
        cancel(c.reason || (c.proto !== t.proto ? "Mode changed. Band switch cancelled." : "No confirmation. Check the dial."));
        return;
      }
      if (c.hz !== t.from) {
        if (!t.wait || (t.route.length && t.route[0] !== c.hz) || (c.hz - t.from) * t.dir <= 0) {
          cancel("Unexpected dial change. Check the radio."); return;
        }
        t.from = c.hz; t.route.shift();
        if (!t.route.length) { trip = null; o.report("Radio on " + mhz(c.hz) + " MHz"); return; }
        t.wait = false; t.next = now + 550; t.deadline = now + 3000;
      }
      if (!t.wait && now >= t.next) step(now);
    }
    function start(route, dir, now) {
      if (trip) return;
      const c = o.check();
      if (c.reason) { o.report(c.reason,true); return; }
      if (!Number.isInteger(c.hz) || ![1,-1].includes(dir) || route.length > 24 ||
          route.some((hz,i) => !Number.isInteger(hz) || (hz - (i ? route[i-1] : c.hz))*dir <= 0)) {
        o.report("Select a nearer preset",true); return;
      }
      trip = {start:now, proto:c.proto, from:c.hz, route:route.slice(), dir:dir};
      step(now);
    }
    return {start:start, tick:tick, cancel:cancel, busy:() => !!trip};
  }

  // A positive SNR is not a clipping indicator.
  function signalGrade(db) {
    return db >= -5 ? "good" : db >= -15 ? "medium" : "weak";
  }

  function matches(rules, worked, cq, db) {
    return !(rules.worked && worked) && (!rules.cq || cq) &&
      (!rules.limit || (Number.isFinite(db) && db >= rules.floor));
  }

  // The caller also checks session control, TX permission, current RX and
  // the original frequency. Missing or malformed state cannot start a tune.
  function tuneState(s, f) {
    return !!s && !!f && [0, 1, true, false].includes(s.atu) && f.open === 1 &&
      [s.tx, s.tune, f.sending, f.cq, f.tx, f.auto, f.nocall].every(v => v === 0 || v === false) &&
      f.next === "" && Number.isSafeInteger(s.freq) && s.freq > 0 && Number.isInteger(s.mode) &&
      Number.isInteger(f.proto) && !!PROTOS[f.proto];
  }

  function baseCall(x){
    if(typeof x!=="string")return "";
    const call=x.trim().toUpperCase().replace(/^<(.*)>$/,"$1");
    return call.split("/").find(s=>/^[A-Z0-9]*[A-Z][A-Z0-9]*\d[A-Z]+$/.test(s)) || call;
  }

  // The radio repeats the last saved call and its age. A new call or a clock
  // that restarted for the same call is a save, even after a gap in reception.
  function logWatcher() {
    let last = null, inQso = false, previousMode = null;
    return function observe(f, now) {
      const active = !!(f.open && f.qso);
      const ended = inQso && !active;
      const watching = !!f.open && previousMode === f.proto;
      inQso = active;
      previousMode = f.open ? f.proto : null;
      const call = f.open && typeof f.logged === "string" ? f.logged.trim().toUpperCase() : "";
      if (!call) {
        last = null;
        return {ended, changed:false, live:false};
      }
      const age = Number.isSafeInteger(f.logged_s) && f.logged_s >= 0 ? f.logged_s : null;
      const gap = last ? (now - last.seen) / 1000 : 0;
      const changed = !last || call !== last.call || (age !== null &&
        (last.age === null || age < last.age || (gap > 5 && age + 4 < last.age + gap)));
      last = {call, age, seen:now};
      // The initial snapshot can refer to an earlier band or mode. Trust the
      // dated log for that case, or when the radio did not send a valid age.
      return {ended, changed, live:changed && watching && age !== null && age < 86400};
    };
  }

  function loggedContact(r,contactDay,bandForHz) {
    if(!r || typeof r!=="object")return null;
    const field=k=>typeof r[k]==="string" ? r[k].trim().toUpperCase() : "";
    const call=field("call"), day=field("qso_date"), time=field("time_on");
    const mode=field("submode") || field("mode");
    if(day!==contactDay || !PROTOS.includes(mode) || !call ||
      !/^(?:[01]\d|2[0-3])[0-5]\d(?:[0-5]\d)?$/.test(time))return null;
    const band=field("band").toLowerCase().replace(/^(\d+)m$/,"$1 m") || bandForHz(Math.round(+field("freq")*1e6)) || "";
    const sec=Number(time.slice(0,2))*3600+Number(time.slice(2,4))*60+Number(time.slice(4,6));
    const when=time.slice(0,2)+":"+time.slice(2,4)+(time.length===6?":"+time.slice(4,6):"")+" UTC";
    return {call,when,mode,band,sec,minute:time.length===4,sent:field("rst_sent"),got:field("rst_rcvd"),grid:field("gridsquare")};
  }
  // Match Finished across the day's logs and activations. Only the server
  // has the original ADIF bytes. Use its stable file + record IDs for export.
  function contactKey(c) { return [c.call,c.mode,c.sec,c.band].join("|"); }
  function adifSelection(rows,day,mode,bandForHz) {
    if (!Array.isArray(rows) || !/^\d{8}$/.test(day) || (mode && !PROTOS.includes(mode))) return null;
    const records=new Map();
    for (const row of rows) {
      if (!row || String(row.qso_date || "").trim()!==day) continue;
      const c=mode && loggedContact(row,day,bandForHz);
      if (mode && (!c || c.mode!==mode)) continue;
      if (typeof row.file!=="string" || !/^[^,\\/\0\r\n]+\.adi$/.test(row.file) ||
          typeof row.id!=="string" || !/^[0-9a-f]{12}$/.test(row.id)) return null;
      const ref=row.file+":"+row.id;
      records.set(c ? contactKey(c) : ref,ref);
    }
    return Array.from(records.values());
  }
  function sameContact(a,b){
    if(a.mode!==b.mode || (a.band && b.band && a.band!==b.band))return false;
    const x=a.call,y=b.call;
    if(x!==y && !(x.split("/").includes(y) || y.split("/").includes(x)))return false;
    return (a.minute || b.minute) ? Math.floor(a.sec/60)===Math.floor(b.sec/60) : Math.abs(a.sec-b.sec)<=4;
  }

  return {PROTOS, powerLimit, canSetPower, signalGrade, matches, tuneState, baseCall, logWatcher, loggedContact, contactKey, adifSelection, sameContact,
          presets, path, mhz, forecast, forecastTime, conditionsFrame, RETRIES, queueInfo, age, activity, meter, blocked, navigator, GROUPS, GROUP_BANDS};
})();
if (typeof module !== "undefined" && module.exports) module.exports = Ft8Desk;
