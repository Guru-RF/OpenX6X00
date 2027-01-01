/* FT8 Mobile. Keep radio commands behind the existing paired session.
 * SPDX-License-Identifier: LGPL-2.1-or-later */
function startFt8Mobile(call, grid) {
  "use strict";
  const MYCALL = call.toUpperCase(), MYGRID = grid.toUpperCase();
  const MYBASE = MYCALL.split("/").reduce(function(a, b) { return b.length > a.length ? b : a; }, "");
  const PROTOS = Ft8Desk.PROTOS, WIDTHS = [83, 50, 167];   /* a signal's width, Hz */
  let radio = null, ft8 = null, ft8At = 0, state = null;
  let replay = true, skew = 0;      /* the radio's clock minus ours, from its slot rows */
  function status(text, error) { if (radio) radio.status(text, error); }
  // Operator action is required to open FT8. Never switch away from another app.
  function otherApp() { return !!(state && state.app && ft8 && !ft8.open); }
  const pad = AppWall.pad, hms = AppWall.hms;
  function radioNow() { return Date.now() + skew; }
  /* "12:00:15" today on the radio's clock, ms */
  function slotMs(t) {
    const now = radioNow(), d = new Date(now);
    let ms = Date.UTC(d.getUTCFullYear(), d.getUTCMonth(), d.getUTCDate(), +t.slice(0, 2), +t.slice(3, 5), +t.slice(6, 8));
    if (ms > now + 60000) ms -= 86400000;
    return ms;
  }
  function snr(n) { return (n >= 0 ? "+" : "-") + pad(Math.abs(n)); }

  const ME = AppWall.loc2ll(MYGRID);
  $("#mygrid").text(MYGRID || "no locator");
  const phone = matchMedia("(max-width:760px), (max-width:1040px) and (max-height:500px) and (orientation:landscape)");
  const viewport = document.querySelector('meta[name=viewport]');
  if (viewport && !/viewport-fit/.test(viewport.content)) viewport.content += ", viewport-fit=cover";
  const prefs = {
    get(key, fallback) { try { return localStorage.getItem("ft8.phone."+key) ?? fallback; } catch (_) { return fallback; } },
    set(key, value) { try { localStorage.setItem("ft8.phone."+key,value); } catch (_) {} }
  };
  let medianSWR=prefs.get("lastSWR","peak")==="median";
  let medianPower=prefs.get("lastPower","peak")==="median";
  let tall=prefs.get("tall","0")==="1";
  let large = prefs.get("large","0") === "1", tapTone = prefs.get("tap","1") === "1";
  // Keep the desktop's dual chart independent of the last phone tab.
  const charts = {"m-wf":["Waterfall","wave"],"m-map":["Map","globe"],"m-none":["List only","list"]};
  const choice = prefs.get("desktopChart","both");
  let desktopChart = Object.keys(charts).includes(choice) ? choice : "both";
  function visiblePane(id) {
    return !document.hidden && (phone.matches ? document.getElementById(id).classList.contains("show") :
      desktopChart === "both" || desktopChart === id);
  }

  /* ================= the map ================= */
  /* the kinds' colours, apps.css's */
  const css = getComputedStyle(document.querySelector(".app-page"));
  function cvar(n) { return css.getPropertyValue(n).trim(); }
  const COL = {me: cvar("--c-me"), pota: cvar("--c-pota"), dx: cvar("--c-dx"), cq: cvar("--c-cq"), oth: cvar("--c-oth"), wk: "#6b7a8f", mine: cvar("--c-mine")};
  let dx = "";
  const map = AppWall.map({me: ME, meCall: MYBASE, colors: COL, focus: function() { return dx; },
                           interactive:true, visible:() => visiblePane("m-map"),
                           key: "ft8", count: function(n) { $("#nst").text(n); $("#n-map").text(n); }});
  const stations = map.stations;
  const svg = document.getElementById("map");
  let drag = null, tapped = null, locked = false;
  function view(x, y, w, h) {
    /* Keep at least half the view on the world. The SVG uses a uniform scale, including when cropped. */
    x = Math.max(-w/2, Math.min(360 - w/2, x));
    y = Math.max(-h/2, Math.min(180 - h/2, y));
    svg.setAttribute("viewBox", [x, y, w, h].join(" "));
    $("#z-near,#z-world").attr("aria-pressed", "false");
  }
  $("#z-in,#z-out").on("click", function() {
    const b = svg.viewBox.baseVal;
    const w = Math.max(2, Math.min(360, b.width * (this.id === "z-in" ? 0.65 : 1/0.65)));
    const h = b.height * w / b.width;
    view(b.x + (b.width - w)/2, b.y + (b.height - h)/2, w, h);
    map.draw();
  });
  $("#z-reset").on("click", function() { $("#z-near").trigger("click"); });
  $("#z-lock").on("click", function() {
    locked = !locked;
    $(this).attr("aria-pressed", String(locked)).text(locked ? "Unlock" : "Lock");
    $("#z-in,#z-out,#z-reset,#z-world,#z-near").prop("disabled", locked);
    svg.classList.toggle("locked", locked);
  });
  svg.addEventListener("pointerdown", function(e) {
    if (!e.isPrimary || e.button !== 0 || drag) return;
    const b = svg.viewBox.baseVal;
    tapped = null;
    drag = {id:e.pointerId, x:e.clientX, y:e.clientY, left:b.x, top:b.y, scale:svg.getScreenCTM().a,
            row:stations[e.target.dataset.call]?.row};
    svg.setPointerCapture(e.pointerId);
  });
  svg.addEventListener("pointermove", function(e) {
    if (!drag || drag.id !== e.pointerId) return;
    const x = e.clientX - drag.x, y = e.clientY - drag.y;
    if (Math.hypot(x, y) > 5) drag.moved = true;
    if (!drag.moved || locked) return;
    const b = svg.viewBox.baseVal;
    view(drag.left - x/drag.scale, drag.top - y/drag.scale, b.width, b.height);
  });
  svg.addEventListener("pointerup", function(e) {
    if (!drag || drag.id !== e.pointerId) return;
    tapped = drag.moved ? null : drag.row;
    drag = null;
  });
  svg.addEventListener("lostpointercapture", function() { drag = null; });
  // Open on click so a touch's synthesized click cannot land on the confirmation dialog.
  svg.addEventListener("click", function() {
    if (tapped) reviewReply(tapped, true);
    tapped = null;
  });

  // One control session for both layouts. No radio command survives a new connection.
  const wire = {keyed:false, syncing:false, fresh:()=>false, cancel:()=>{}, pick:()=>false, resample:()=>false};
  const el = id => document.getElementById(id);
  function digitalMeter(){
    const live=D.meter(), digital=D.meter();
    let completed=null, collecting=false;
    function reset(){
      live.reset();
      digital.reset();
      collecting=false;
    }
    function forget(){
      completed=null;
      digital.reset();
      collecting=false;
      live.forget();
    }
    function frame(head,body,now){
      if(!live.frame(head,body,now))return false;
      if(head==="t"){
        if(ft8 && ft8.open && ft8.sending && state && !state.tune){
          digital.frame(head,body,now);
          collecting=true;
        }
      }else if(collecting){
        // Never finish a burst on a timeout or a tab transition. The first
        // received meter frame must also be fresh relative to the TX frames.
        digital.frame(head,body,now);
        const m=digital.read(now);
        completed=m.last?m:null;
        digital.reset();
        collecting=false;
      }
      return true;
    }
    function read(now){
      const m=live.read(now);
      if(!m.fresh || m.tx)return m;
      if(completed)return {...completed,db:m.db};
      return {...m,sample:null,last:false,peak:null,swrStats:null,count:0};
    }
    return {read,frame,key:live.key,reset,forget};
  }
  const D = Ft8Desk, meter = digitalMeter(), activity = D.activity(), sheet = el("sheet");
  let online = false, stalled = false, auth = null, scale = null, cap = null, rows = [], weather = null;
  let liveTx = false, txEdges = [], pending = null, tuneTimer = null, tuningAt = 0, rxFrames = 0;
  let lastId = 0, selected = null, revision = 0, display = "", lastTxMsg = "";
  let cacheFailed = false, cacheLoading = false, lastStats = 0;
  let nextCache = 0;
  let wasFresh = false;
  const slotCalls = Object.create(null);
  const ticks = () => performance.now();
  function write(id, text) {
    const n = el(id), value = String(text);
    if (n.textContent !== value) n.textContent = value;
  }
  function show(id, visible) { const n=el(id); if (n.hidden === !!visible) n.hidden = !visible; }
  function pressed(id, on) {
    const n=el(id), value=String(!!on);
    if(n.getAttribute("aria-pressed") !== value) n.setAttribute("aria-pressed",value);
  }
  // TX notifications can precede both app and panel snapshots. Treat
  // either source as a lock. A new RX reading is required to unlock.
  let ft8Serial=0, stopReadback="", lastResult="";
  wire.ask=askAccess;
  wire.draw=()=>render();
  wire.stop=stop;
  wire.stopping=()=>!!pending?.stop;
  wire.pause=()=>{replay=true;};
  wire.review=(item)=>valid(item) && item.rev===revision;
  wire.sendReply=item=>submitReply(item);
  function ready() { return !!(!wire.syncing && online && !stalled && state && ft8 && auth && meter.read(ticks()).fresh); }
  function inTx() { return !!(wire.keyed || state && (state.tx || state.tune) || ft8 && ft8.sending || meter.read(ticks()).tx); }
  function allowed() { return !!(ready() && auth.role !== "view" && radio && !radio.can()); }
  function transmitOK() { return !!(allowed() && auth.tx && !ft8.nocall); }
  function powerBlocked(){
    return !D.canSetPower(state, ft8, ready() && wire.fresh() && !document.hidden, inTx(), cap);
  }
  function reason(panel) {
    return D.blocked(state,ft8,ready(),inTx(),panel) || wire.autoLabel?.() || radio.can() || (auth.role === "view" ? "Pair this browser to operate" : "") ||
      (document.hidden ? "Page in background" : "");
  }
  function busy() { return !!(trip.busy() || pending || tuneTimer || tuningAt); }
  function act(s, rf) {
    if (!ready() || document.hidden) { status("Waiting for live radio data",true); return false; }
    if (auth.role === "view") { status("Pair this browser to operate",true); return false; }
    if (inTx() || !wire.fresh()) { status("Waiting for live RX"); return false; }
    if (rf && !transmitOK()) { status("Check callsign and TX permission",true); return false; }
    if (!radio.act(s)) return false;
    return true;
  }
  const trip = D.navigator({
    check:() => ({hz:state && state.freq, proto:ft8 && ft8.proto, reason:reason()}),
    act:act, release:s => radio.send(s), report:status
  });
  const wf = AppWall.waterfall({now:radioNow, mobile:()=>phone.matches, draw:marks, click:function(hz) {
    if (!tapTone) { status("Waterfall tuning is off in Display"); return; }
    if (askAccess() || !allowed() || !ft8.open || inTx() || busy()) return;
    tone(Math.round((hz - WIDTHS[ft8.proto]/2) / 5) * 5);
  }});
  function overlay() { if (visiblePane("m-wf")) wf.redraw(); }
  const wfPauses=new Set();
  function marks(c,W,H) {
    const mobile=phone.matches, rowT=wf.rowT;
    // The bitmap and its overlay use the identical crop. Keep the existing 256 samples
    // for the desktop view, with the newest 128 filling the phone.
    const visible=mobile?wf.rows/2:wf.rows, rh=H/visible, slot=ft8 && ft8.slot || 15000;
    let i=0, lastLabel=-60;
    while (i<rowT.length && i<visible) {
      const s=Math.floor(rowT[i]/slot)*slot;
      let j=i;while(j+1<rowT.length && rowT[j+1]>=s) j++;
      const top=i*rh, y=(j+1)*rh;
      if(j+1<rowT.length && y<H) {
        c.fillStyle="rgba(188,214,241,.55)";c.fillRect(0,y,5,1);c.fillRect(W-5,y,5,1);
        if(y>=15 && y-lastLabel>=(mobile?42:36)) {
          lastLabel=y; const label=mobile?hms(s).slice(3):hms(s);
          c.font=(mobile?"10px ":"11px ")+AppWall.MONO;c.textBaseline="top";
          const tw=Math.ceil(c.measureText(label).width)+6;
          c.fillStyle="rgba(6,14,24,.75)";c.fillRect(W-tw,y-13,tw,13);
          c.fillStyle="#afc7df";c.fillText(label,W-tw+3,y-12);
        }
      }
      if(!mobile && slotCalls[s] && y-top>18)
        wf.labels(c,W,slotCalls[s],top,Math.min(y,H),WIDTHS[ft8.proto]);
      i=j+1;
    }
    if(wfPauses.size){
      c.save();
      c.strokeStyle="rgba(185,207,230,.65)";
      c.setLineDash([3,5]);
      for(let k=1;k<Math.min(rowT.length,visible);k++){
        if(!wfPauses.has(rowT[k]) || rowT[k-1]-rowT[k]<3000)continue;
        const y=Math.round(k*rh)+.5;
        c.beginPath();c.moveTo(0,y);c.lineTo(W,y);c.stroke();
      }
      c.restore();
    }
    // Mark when a TX actually began at the extreme left, leaving the signals visible.
    c.fillStyle="#fa8189";
    for (const edge of txEdges) {
      const row=wf.rowAt(edge);
      if(row<0 && (!rowT.length || edge<rowT[0])) continue;
      if (row<visible) c.fillRect(0,Math.max(0,Math.round(row*rh)),8,2);
    }
    if (!ft8 || !ft8.open) return;
    const start=wf.hzX(ft8.txf,W),end=wf.hzX(ft8.txf+(WIDTHS[ft8.proto]||50),W);
    if (end<0 || start>W) return;
    const x=(start+end)/2;
    c.fillStyle=liveTx?"rgba(255,111,125,.18)":"rgba(255,111,125,.07)";
    c.fillRect(start,0,end-start,H);
    c.strokeStyle=liveTx?"#ff6e80":"rgba(255,140,146,.8)";
    c.lineWidth=1;c.beginPath();c.moveTo(start,0);c.lineTo(start,H);c.moveTo(end,0);c.lineTo(end,H);c.stroke();
    c.fillStyle="#ff8790";c.fillRect(start-1,0,end-start+2,2);
    c.beginPath();c.moveTo(x-4,H);c.lineTo(x,H-5);c.lineTo(x+4,H);c.fill();
  }
  function qsoKind(m) {
    if (/^CQ[ _]/.test(m)) return 6;
    if (/ (RR73|RRR)$/.test(m)) return 4;
    if (/ 73$/.test(m)) return 5;
    if (/ R[+-]\d\d$/.test(m)) return 3;
    if (/ [+-]\d\d$/.test(m)) return 2;
    if (/ [A-R]{2}\d\d$/.test(m)) return 1;
    return 0;
  }
  function showTx(f) {
    const msg = f && f.next ? f.next.replace(/^CQ_/, "CQ ") : "", k = qsoKind(msg);
    const q=D.queueInfo(f);
    write("repeats",q.count ? "1 queued · "+(q.detail || "Attempts unknown") : "0 queued");
    write("queued-message",q.message); show("queued-message",!!q.message);
    const g4 = MYGRID.slice(0, 4), me = MYCALL || "MYCALL", s = stations[dx];
    const rep = s && typeof s.snr === "number" ? snr(s.snr) : "±NN";
    const d = dx || "…";
    const msgs = [d + " " + me + " " + g4, d + " " + me + " " + rep, d + " " + me + " R" + rep, d + " " + me + " RR73", d + " " + me + " 73", "CQ " + me + " " + g4];
    if (k) msgs[k - 1] = msg;
    const $g = $("#txgrid").empty();
    if (msg && !k) $g.append($("<div class='tx next'>").text(msg));
    msgs.forEach(function(m, i) {
      const n = i + 1, $t = $("<div class='tx'>").append($("<b>").text("Tx" + n), $("<span>").text(m));
      if (n === k) $t.addClass("next").toggleClass("live", !!(f && f.sending));
      else if (f && f.qso && k && k < 6 && n < k) $t.addClass("done");
      $g.append($t);
    });
  }

  // The server replays its last 48 untagged rows, which may be from another band.
  // Show them as history, but never offer an RF action or count them as local reception.
  let slot = "", slotCount = 0;
  const history = el("rx"), dec = el("dec");
  // Hold DOM inserts while the operator reads older rows. Decodes, meter data, expiry
  // and the live radio continue even when list movement is explicitly paused.
  const held = new Map([[dec,[]],[history,[]]]);
  let paused = false, unread = false;
  const currentList = () => phone.matches && el("m-rx").classList.contains("show") ? history : dec;
  // Filters are browser preferences, entirely separate from the decoder and logbook.
  const rules={worked:prefs.get("hideWorked","0")==="1", cq:prefs.get("cqOnly","0")==="1",
    limit:prefs.get("useSNR","0")==="1", floor:Number(prefs.get("minSNR","-15"))};
  if(!Number.isInteger(rules.floor) || rules.floor < -30 || rules.floor > 20)rules.floor=-15;
  const filtering=()=>rules.worked || rules.cq || rules.limit;
  // The radio supplies a worked flag on CQ decodes. Use the logbook too for ordinary messages.
  let workedCalls=new Set();
  function applyRule(row) {
    const worked = rules.worked && (row.classList.contains("worked") || workedCalls.has(D.baseCall(row.dataset.call)));
    const match = D.matches(rules, worked, row.classList.contains("cq"), Number(row.dataset.snr));
    row.classList.toggle("filtered-out", !match);
  }
  function recheckRows(){
    for(const row of dec.querySelectorAll(".message"))applyRule(row);
    for(const row of held.get(dec))applyRule(row);
    refreshLists();
  }
  function reflectRules(){
    const active=filtering(), tag=el("feed-all");
    tag.dataset.active=active ? "1" : "0";
    tag.title=active ? "Edit active report filters" : "Filter reports";
    for(const [id,v] of [["omit-worked",rules.worked],["only-cq",rules.cq],["filter-snr",rules.limit]]){
      pressed(id,v);write(id,v?"On":"Off");
    }
    el("limit-controls").dataset.on=rules.limit?"1":"0";
    const slider=el("limit-snr");
    slider.value=rules.floor;slider.disabled=!rules.limit;
    const label=(rules.floor>0 ? "+" : "")+rules.floor+" dB";
    write("limit-value",label);slider.setAttribute("aria-valuetext",label);
    el("limit-minus").disabled=!rules.limit || rules.floor<=-30;
    el("limit-plus").disabled=!rules.limit || rules.floor>=20;
    el("clear-filters").disabled=!active && rules.floor===-15;
  }
  function changeRules(patch){
    Object.assign(rules,patch);
    if(!paused)flush(dec);
    dec.scrollTop=0;reflectRules();recheckRows();
    prefs.set("hideWorked",Number(rules.worked));
    prefs.set("cqOnly",Number(rules.cq));
    prefs.set("useSNR",Number(rules.limit));
    prefs.set("minSNR",rules.floor);
  }
  function bindRules(){
    el("omit-worked").onclick=()=>changeRules({worked:!rules.worked});
    el("only-cq").onclick=()=>changeRules({cq:!rules.cq});
    el("filter-snr").onclick=()=>changeRules({limit:!rules.limit});
    el("limit-minus").onclick=()=>changeRules({floor:Math.max(-30,rules.floor-1)});
    el("limit-plus").onclick=()=>changeRules({floor:Math.min(20,rules.floor+1)});
    el("limit-snr").oninput=e=>changeRules({floor:e.target.valueAsNumber});
    el("clear-filters").onclick=()=>changeRules({worked:false,cq:false,limit:false,floor:-15});
    el("filters-done").onclick=()=>sheet.close();
    const tab=el("feed-all");
    let start=null,skip=false;
    const reset=()=>{
      if(start)clearTimeout(start.timer);
      tab.classList.remove("holding");start=null;
    };
    tab.addEventListener("contextmenu",e=>e.preventDefault());
    tab.addEventListener("pointerdown",e=>{
      reset();skip=false;
      if(e.button!==0 || e.isPrimary===false)return;
      start={id:e.pointerId,x:e.clientX,y:e.clientY,t:ticks(),timer:setTimeout(()=>tab.classList.add("holding"),500)};
      try{tab.setPointerCapture(e.pointerId);}catch(_){}
    });
    function inside(e){
      const r=tab.getBoundingClientRect();
      return e.clientX>=r.left && e.clientX<=r.right && e.clientY>=r.top && e.clientY<=r.bottom &&
        Math.hypot(e.clientX-start.x,e.clientY-start.y)<16;
    }
    tab.addEventListener("pointermove",e=>{
      if(start && start.id===e.pointerId && !inside(e)){skip=true;reset();}
    });
    tab.addEventListener("pointerup",e=>{
      if(!start || start.id!==e.pointerId)return;
      const valid=inside(e), long=ticks()-start.t>=500;
      skip=!valid || long;reset();
      if(long && valid && !document.hidden && !sheet.open)openSheet("report-filters");
    });
    for(const ev of ["pointercancel","lostpointercapture"])tab.addEventListener(ev,()=>{if(start){skip=true;reset();}});
    window.addEventListener("blur",()=>{skip=true;reset();});
    tab.addEventListener("click",e=>{
      if(skip && (e.detail || e.pointerType)){
        skip=false;e.preventDefault();e.stopImmediatePropagation();
      }
    },true);
    reflectRules();
  }
  // A finished QSO is a radio log entry. The live notification can precede
  // the day's ADIF write. Reconcile it by UTC time, mode and station call.
  let saved=[], recent=[], showingLog=false, contactDay="", readingLog=false;
  let haveLog=false, logFailed=false, logDirty=true, logDue=0, logNext=0;
  let observeLog=D.logWatcher(), followUp=false;
  const logMode=()=>ft8 && PROTOS[ft8.proto] || "FT8";
  const activeLog=()=>showingLog && currentList()===dec;
  const utcDay=(ms=radioNow())=>new Date(ms).toISOString().slice(0,10).replace(/-/g,"");
  function checkLogDay(){
    const today=utcDay();
    if(contactDay===today)return;
    contactDay=today; saved=[]; recent=[]; settled.clear(); haveLog=false;
    logFailed=false; logDirty=true; followUp=false; logDue=logNext=0;
    el("saved-rows").replaceChildren();el("saved-list").scrollTop=0;
    drawLog();
  }
  function loggedContact(row) {
    return D.loggedContact(row, contactDay, AppWall.band);
  }
  // A sign-off or the end of an exchange only prompts a read. Neither one
  // is proof that the radio saved a QSO. Coalesce hints, including during TX.
  function requestLogCheck() {
    if (!logDirty) logDue=ticks()+750;
    logDirty=true;
    followUp=true;
  }
  const settled=new Set();
  function reconcileSaves(){
    if(!recent.length)return;
    // Only reconcile provisional notifications. Never merge authoritative
    // ADIF records with nearby times, even on the same station and band.
    recent=recent.filter(entry=>{
      let nearest=null, distance=Infinity;
      for(const row of saved){
        const diff=Math.abs(row.sec-entry.sec);
        if(diff>=distance || diff>60 || settled.has(D.contactKey(row)))continue;
        if(!D.sameContact(row,entry) &&
          !(diff<=15 && D.sameContact(row,{...entry,sec:row.sec})))continue;
        nearest=row; distance=diff;
      }
      if(!nearest)return true;
      settled.add(D.contactKey(nearest));
      return false;
    });
  }
  function freshContact(f){
    // Use only an actual save notification. Decodes and outgoing 73s are not log entries.
    checkLogDay();
    const ms=radioNow()-f.logged_s*1000;
    const entry=loggedContact({call:f.logged,mode:logMode(),qso_date:utcDay(ms),
      time_on:hms(ms).replace(/:/g,""),band:state ? AppWall.band(state.freq) : ""});
    if(entry && !recent.some(c=>D.sameContact(c,entry))){
      recent.push(entry);reconcileSaves();workedCalls.add(D.baseCall(entry.call));
      if(rules.worked)recheckRows();
      drawLog();
    }
  }
  function drawLog(){
    const mode=logMode(), list=saved.concat(recent).filter(c=>c.mode===mode);
    const count=list.length;
    write("feed-finished-count",haveLog || count ? count : "—");
    el("feed-finished").setAttribute("aria-label","Finished "+mode+" QSOs today UTC"+(haveLog || count ? ", "+count : ""));
    if(!activeLog())return;
    const body=el("saved-list"), frag=document.createDocumentFragment(), top=body.scrollTop;
    for(const c of list.sort((a,b)=>b.sec-a.sec)){
      const row=document.createElement("div");row.className="saved-row";row.setAttribute("role","listitem");
      const add=(tag,v)=>{const part=document.createElement(tag);part.textContent=v;row.append(part);};
      add("b",c.call);
      add("span",[c.band,c.grid].filter(Boolean).join(" · "));
      add("time",c.when);
      if(c.sent || c.got)add("small",[c.sent && "Sent "+c.sent,c.got && "Rcvd "+c.got].filter(Boolean).join("   "));
      frag.append(row);
    }
    el("saved-rows").replaceChildren(frag);
    const msg=logFailed ? "Radio log unavailable. Tap Finished to retry." :
      count ? "" : !haveLog ? (readingLog ? "Reading the radio log…" : "Waiting for live RX…") :
      "No finished "+mode+" QSOs today (UTC).";
    write("log-empty",msg);show("log-empty",!!msg);
    body.scrollTop=top;
  }
  function refreshLog(){
    if(document.hidden || !ready() || inTx() || busy() || readingLog ||
       (!logDirty && ticks()<logNext) || ticks()<logDue)return;
    checkLogDay();
    const requested=contactDay, before=saved.length;
    logDirty=false;readingLog=true;logFailed=false;
    function done(data){
      readingLog=false;checkLogDay();
      if(requested!==contactDay){logDirty=true;drawLog();return;}
      logFailed=!data || !Array.isArray(data.qsos);
      if(!logFailed){
        const byKey=new Map(), calls=new Set();
        for(const row of data.qsos){
          const call=D.baseCall(row && row.call);
          if(call)calls.add(call);
          const c=loggedContact(row);
          if(c)byKey.set(D.contactKey(c),c);
        }
        saved=Array.from(byKey.values());
        reconcileSaves();
        for(const entry of recent)calls.add(D.baseCall(entry.call));
        workedCalls=calls;
        if(rules.worked)recheckRows();
        haveLog=true;
      }
      // A GUI log write can trail the live save. Retry once in RX if it
      // hasn't appeared yet. Never consume a hint that arrived during a read.
      const retry=followUp && (logFailed || recent.length || saved.length<=before);
      if (!logDirty) followUp=false;
      logNext=ticks()+(retry ? 3500 : logFailed || recent.length ? 30000 : ft8 && ft8.open ? 60000 : 180000);
      drawLog();
    }
    readRadio("/api/logs","json",done,()=>done(null));
  }
  // Ask the Logs page's read-only export route for the original records. A
  // live "saved" notice can precede the ADIF write, so re-read on each tap.
  let exporting=null, adifResult="", adifContext="", adifWarning=false;
  const exportMode=()=>el("adif-scope").value==="all" ? "" : logMode();
  function adifControls() {
    const day=utcDay(), context=day+"-"+exportMode();
    if (context!==adifContext) { adifResult=""; adifWarning=false; adifContext=context; }
    write("adif-mode",logMode());
    el("adif-download").disabled=!!exporting || !ready();
    el("adif-scope").disabled=!!exporting;
    el("adif-status").dataset.warn=adifWarning?"1":"0";
    write("adif-status",exporting?"Reading the radio log…":adifResult ||
      "All bands · "+day.slice(0,4)+"-"+day.slice(4,6)+"-"+day.slice(6)+" UTC");
  }
  async function downloadToday() {
    if (exporting || !ready() || document.hidden) return;
    const day=utcDay(), mode=exportMode(), ctrl=new AbortController();
    const timer=setTimeout(()=>ctrl.abort(),15000);
    const opts={cache:"no-store",mode:"same-origin",redirect:"error",signal:ctrl.signal};
    const current=()=>sheet.open && display==="options" && ready() && !document.hidden &&
      utcDay()===day && mode===exportMode() && !ctrl.signal.aborted;
    exporting=ctrl; adifResult=""; adifWarning=false; adifControls();
    try {
      const response=await fetch("/api/logs",opts);
      if(!response.ok) throw Error();
      const {qsos}=await response.json();
      if(!current()) return;
      const refs=D.adifSelection(qsos,day,mode,AppWall.band);
      if(!refs) throw Error();
      if(!refs.length) {
        adifResult="No saved "+(mode?mode+" ":"")+"QSOs today (UTC).";
        return;
      }
      const body=new URLSearchParams({fmt:"adi",sel:refs.join(",")});
      const result=await fetch("/logs/export",{...opts,method:"POST",body});
      if(!result.ok) throw Error();
      const bytes=await result.arrayBuffer();
      if(!current()) return;
      // An edit between selection and export can make a record ID disappear.
      // Check completeness without re-encoding text or changing tag lengths.
      const text=new TextDecoder().decode(bytes), count=(text.match(/<eor>/gi)||[]).length;
      if(!/<eoh>/i.test(text) || !/<eor>\s*$/i.test(text) || count<refs.length) {
        adifWarning=true; adifResult="Incomplete log. Download again after the radio finishes saving.";
        return;
      }
      const a=document.createElement("a");
      a.download="OpenX6X00-"+(mode||"All")+"-"+day+"-UTC.adi";
      a.href=URL.createObjectURL(new Blob([bytes],{type:"application/octet-stream"}));
      a.hidden=true; el("adif-tools").append(a);
      try { a.click(); } finally { a.remove(); setTimeout(()=>URL.revokeObjectURL(a.href),60000); }
      adifResult=count+" saved "+(count===1?"QSO":"QSOs")+" · "+a.download;
    } catch (_) {
      if(sheet.open && display==="options") {
        adifWarning=true;
        adifResult="Couldn’t download the log. Check the connection and try again.";
      }
    } finally {
      clearTimeout(timer);
      exporting=null; adifControls();
    }
  }
  el("adif-scope").onchange=adifControls;
  el("adif-download").onclick=downloadToday;
  sheet.addEventListener("close",()=>{ if (exporting) exporting.abort(); });
  function chooseLog(on){
    showingLog=on;show("finished",on);show("dec",!on);
    if(on){
      checkLogDay();el("saved-list").scrollTop=0;
      if(!readingLog){logDirty=true;logDue=0;}
      refreshLog();drawLog();
    }
    syncFeed();
  }
  function syncFeed() {
    const list = currentList(), qso = list === history;
    if (!phone.matches || qso) unread = false;
    for (const b of document.querySelectorAll("[data-feed]")) pressed(b.id,b.dataset.feed === (activeLog() ? "finished" : qso ? "qso" : "all"));
    const received = dec.querySelectorAll(".message").length;
    const total = filtering() ? dec.querySelectorAll(".message:not(.filtered-out)").length : received;
    write("filter-count",total+" of "+received+" reports visible");
    el("feed-all").setAttribute("aria-label","All, "+total+" reports, "+(filtering()?"filters on":"no filters")+". Tap when selected to filter.");
    write("feed-total",total > 99 && phone.matches ? "99+" : total);
    const replies=history.querySelectorAll(".message,.note").length;
    write("feed-replies",replies > 99 && phone.matches ? "99+" : replies);
    el("feed-qso").classList.toggle("unread",unread);
    pressed("pause-list",paused);
    const pauseLabel=(paused ? "Resume" : "Pause")+" activity and QSO messages";
    el("pause-list").setAttribute("aria-label",pauseLabel);
    el("pause-list").title=pauseLabel;
    el("clear-phone").disabled=el("b-clear").disabled=activeLog();
    el("pause-mark").setAttribute("href",paused ? "#ft-play" : "#ft-pause");
    updateLatest();
  }
  function updateLatest() {
    // Desktop panes can be scrolled independently. Pausing freezes both lists,
    // never the radio, saved contacts or meters.
    function badge(id, list, visible) {
      const queued=held.get(list);
      const n=list===history ? queued.length : queued.filter(r=>!r.classList.contains("filtered-out")).length;
      show(id,visible && (paused || n>0 || list.scrollTop>24));
      write(id,paused ? "Resume" + (n ? " · " + n + " new" : "") : n ? "↑ " + n + " new" : "↑ Latest");
    }
    badge("latest",currentList(),!activeLog());
    badge("rx-latest",history,!phone.matches);
  }
  function trim(list) {
    while (list.children.length > (list === dec ? 401 : 151)) list.lastElementChild.previousElementSibling.remove();
  }
  function flush(list) {
    const pending = held.get(list);
    if (pending.length) { list.prepend(...pending.reverse()); pending.length = 0; trim(list); }
    list.scrollTop = 0;
  }
  function resumeLists() {
    paused = false;
    for (const list of held.keys()) flush(list);
    refreshLists();
  }
  for (const list of held.keys()) {
    list.addEventListener("scroll",function() {
      if (paused || (phone.matches && list!==currentList()) || (list===dec && activeLog())) return;
      if (list.scrollTop <= 1 && held.get(list).length) { flush(list); refreshLists(); }
      else updateLatest();
    },{passive:true});
  }
  function latest(list) {
    if (paused) return resumeLists();
    flush(list);
    refreshLists();
  }
  el("latest").onclick = () => latest(currentList());
  el("rx-latest").onclick = () => latest(history);
  el("pause-list").onclick = function() {
    if (paused) resumeLists();
    else { paused=true; syncFeed(); }
  };
  function resetDial() {
    revision++;
    wire.cancel();
    paused = unread = false; replyRows.clear();
    if (sheet.open && ["choose","reply","match"].includes(display)) sheet.close();
    for (const list of [history,dec]) {
      held.get(list).length = 0;
      list.querySelectorAll(".message,.note").forEach(n => n.remove());
      list.scrollTop = 0;
    }
    drag = tapped = selected = null; dx = slot = lastTxMsg = ""; slotCount = 0; txEdges = [];
    Object.keys(slotCalls).forEach(k => delete slotCalls[k]);
    Object.keys(stations).forEach(k => delete stations[k]);
    map.hl = ""; map.draw(); show("qsoinfo",false); write("rx-dx","—");
    wfPauses.clear(); wf.reset("Waiting for audio from the radio");
    activity.clear(); write("slotn","Listening"); refreshLists(); lastStats = 0;
    meter.forget();
  }
  function focus(call) {
    dx = (call || "").replace(/^<(.*)>$/, "$1");
    const s = stations[dx];
    write("rx-dx",dx || "—"); write("q-call",dx); show("qsoinfo",!!dx);
    write("q-more",s ? "· " + s.g.slice(0,4) + (s.d ? " · " + s.d + " km" : "") : "");
    map.soon();
  }
  function refreshLists() {
    const n = dec.querySelectorAll(".message:not(.filtered-out)").length;
    const rx = history.querySelectorAll(".message,.note").length;
    write("n-dec",n); write("n-rx",rx);
    show("dec-empty",!n); show("rx-empty",!rx);
    write("dec-empty",filtering() && dec.querySelector(".message") ? "No matches. Tap All to change filters." : "Waiting for decodes on this frequency");
    syncFeed();
  }
  let updateLists = false;
  function insert(list, row) {
    if(list===dec)applyRule(row);
    if (list === history && row.classList.contains("t4") && !row.classList.contains("past")) unread=true;
    if (paused || list.scrollTop > 1 || held.get(list).length) {
      const buffer=held.get(list);
      buffer.push(row);
      if (buffer.length > (list===dec ? 400 : 150)) buffer.shift();
    } else {
      const follow = list.scrollTop <= 24;
      list.prepend(row); trim(list);
      if (follow) list.scrollTop = 0;
    }
    if (!updateLists) requestAnimationFrame(function() {
      updateLists = false; refreshLists(); overlay();
    });
    updateLists = true;
  }
  function note(text, cls) { insert(history,$("<div class='note'>").addClass(cls || "").text(text)[0]); }
  function details(r) {
    const d = r.d > 0 ? (r.mi ? Math.round(r.d*0.621371) + " mi" : r.d + " km") : "";
    return [r.k,d].filter(Boolean).join(" · ");
  }
  function valid(r) { return r.id > 0 && lastId - r.id < 48 && lastId >= r.id && ticks() < r.expires; }
  function validSelection() {
    return selected && selected.rev === revision && valid(selected.row) &&
      (!selected.fromMap || stations[selected.row.c]?.row === selected.row);
  }
  function reviewReply(r, fromMap, row) {
    if (!valid(r)) { status("This decode has expired. Select a newer one.",true); return; }
    if (row && wire.pick(row, {id:r.id, rev:revision, expires:r.expires, call:r.c}, r.msg)) return;
    if (askAccess() || !allowed()) return;
    if (inTx() || !ft8.open || busy()) { status("Wait for the radio to return to RX",true); return; }
    selected = {row:r, rev:revision, fromMap};
    write("reply-text",r.msg);
    write("reply-info",[details(r),snr(r.snr)+" dB",r.f+" Hz",r.w ? "Worked before" : ""].filter(Boolean).join(" · "));
    write("answer","Reply to " + r.c + " & arm TX");
    openSheet("reply");
  }
  const replyRows=new Map();
  function expireRows(){
    for(const [row,r] of replyRows){
      if(valid(r))continue;
      replyRows.delete(row);
      row.disabled=true;
      row.classList.add("expired");
      row.title+=" · Expired";
      row.setAttribute("aria-label",row.title);
    }
  }
  function message(r, t, msg, past) {
    const decode = r.t >= 2 && r.t <= 4, canReply = decode && !past && !!r.c;
    const row = document.createElement(canReply ? "button" : "div");
    row.className = "message t" + r.t + (r.t === 3 ? (r.w ? " cq" : " cq new") : "") +
      (r.w ? " worked" : "") + (r.p ? " pota" : "") + (past ? " past" : "");
    function span(cls,value) {
      const n = document.createElement("span"); n.className = cls; n.textContent = value; row.append(n); return n;
    }
    span("time",past ? "History" : t || "—");
    const signal=decode && Number.isFinite(r.snr);
    const db=span("db",signal ? snr(r.snr) : r.t===5 ? "TX" : decode ? "—" : "");
    if (decode) {
      const parity = document.createElement("span");
      parity.className = "parity " + (r.odd ? "slot-b" : "slot-a");
      parity.textContent = r.odd ? "B" : "A";
      db.prepend(parity);
    }
    if(signal){
      row.dataset.snr=String(r.snr);
      const grade = D.signalGrade(r.snr);
      db.dataset.signal=grade;
      db.setAttribute("aria-label","Slot "+(r.odd ? "B" : "A")+", "+r.snr+" dB, "+grade+" signal");
    }
    span("msg",msg);
    span("hz",decode ? r.f + " Hz" : "");
    const region = span("region",details(r)), flag = AppWall.flag(r.c);
    if (flag) region.prepend(flag);
    if (decode && r.c) row.dataset.call = r.c;
    row.title = [t,msg,details(r),r.w === 2 ? "Worked on this band and mode" : r.w ? "Worked before" : "",past ? "Earlier session or band" : ""].filter(Boolean).join(" · ");
    if (canReply) {
      row.dataset.id = r.id;
      replyRows.set(row,r);
      row.addEventListener("click",() => reviewReply(r, false, row));
      row.onmouseenter = function() { map.hl = r.c; map.soon(); };
      row.onmouseleave = function() { map.hl = ""; map.soon(); };
    }
    return row;
  }
  AppWall.ready(function() {
    document.querySelectorAll(".message[data-call]").forEach(row => {
      const region = row.querySelector(".region"), flag = AppWall.flag(row.dataset.call);
      if (flag && !region.querySelector(".flag")) region.prepend(flag);
    });
  });
  function addRow(r) {
    if (!ft8 || !ft8.open || !state || !Number.isInteger(r.id) || r.id <= lastId || typeof r.x !== "string") return;
    lastId = r.id; expireRows(); r.expires=ticks()+300000;
    const past = replay;
    const m = /^(\d\d:\d\d:\d\d) ?(.*)$/.exec(r.x), t = m ? m[1] : "", msg = m ? m[2] : r.x;
    if (r.t === 0) {
      const rx = /^RX (.*) (\d\d:\d\d:\d\d)/.exec(r.x);
      if (rx && !past) {
        const off = slotMs(rx[2]) - Date.now();
        skew = Math.abs(off) > 2000 && Math.abs(off) < 3600000 ? off : 0;
      } else if (!rx && !past) note(r.x);
      return;
    }
    if (!past && r.t === 1) { const call = /with (\S+)/i.exec(msg); if (call && ft8.qso && !ft8.cq) focus(call[1]); }
    if (!past && r.t === 5) lastTxMsg = msg;
    if (!past && (r.t === 4 || r.t === 5) && /(?:^|\s)(?:73|RR73)\s*$/.test(msg)) requestLogCheck();
    if (r.t >= 2 && r.t <= 4) {
      r.msg = msg;
      insert(dec,message(r,t,msg,past));
      if (!past) {
        if (slot !== t) { slot = t; slotCount = 0; }
        write("slotn",++slotCount + " in slot");
        activity.add(r,ticks()); lastStats = 0;
        const cls = r.t === 4 ? "me" : r.t !== 3 ? "oth" : r.w ? "wk" : r.p ? "pota" : /^CQ DX /.test(msg) ? "dx" : "cq";
        map.heard(r.c,r.g,cls,{k:r.k,d:r.d,snr:r.snr,row:r});
        if (t) {
          const s = slotMs(t);
          (slotCalls[s] = slotCalls[s] || []).push({c:r.c || msg.split(" ")[1] || msg, f:r.f,col:COL[cls]});
          Object.keys(slotCalls).forEach(k => { if (+k < s - 600000) delete slotCalls[k]; });
        }
      }
    }
    if ([1,4,5].includes(r.t) || (dx && (r.c === dx || msg.split(" ").slice(0,2).includes(dx)))) {
      insert(history,message(r,t,msg,past));
    }
  }
  el("b-clear").onclick = function() {
    held.get(dec).length = 0;
    dec.querySelectorAll(".message").forEach(row => row.remove());
    slot = ""; slotCount = 0; write("slotn","Listening"); refreshLists();
  };

  // Radio reads stay on the same origin.
  function readRadio(url, dataType, ok, fail) {
    $.ajax({url:url, dataType:dataType, cache:false, timeout:7000, success:ok, error:fail});
  }
  function loadPresets() {
    readRadio("/api/digital_modes","json",function(data) {
      rows = Array.isArray(data) ? data : [];
      if (sheet.open && display === "choose") drawBands();
    },function() { rows = []; if (sheet.open && display === "choose") drawBands(); });
  }
  // The radio owns the forecast, Internet request and cooldown. Older firmware
  // can still serve the saved file, but cannot take a refresh command.
  let sharedWx=null, wxDue=0, wxAck=0, wxError="", wxChecked=false;
  function conditionsUpdate(frame) {
    const next=D.conditionsFrame(frame);
    if (!next) return;
    if (wxAck || next.busy) wxChecked=true;
    wxAck=0; wxError=""; wxDue=ticks()+1000*next.wait;
    sharedWx=next;
    if (next.data || !next.failed) weather=next.data;
    cacheFailed=false;
    drawStats();
  }
  function readCache() {
    if (cacheLoading || inTx() || document.hidden || !ready() || ticks()<nextCache) return;
    if (sharedWx) {
      nextCache=ticks()+10000;
      radio.send("conditions get");
      return;
    }
    cacheLoading=true;
    function done(text) {
      cacheLoading=false;
      if (sharedWx) return;
      const parsed=typeof text==="string" && text.length<=8192 ? D.forecast(text) : null;
      cacheFailed=!(parsed && (parsed.ratings.some(pair=>pair.some(Boolean)) || parsed.sfi!=null || parsed.k!=null));
      if (!cacheFailed) weather=parsed;
      nextCache=ticks()+10000;
      drawStats();
    }
    readRadio("/files/conditions.txt","text",done,()=>done(null));
  }
  function refreshUi() {
    const now=ticks(), wait=Math.max(0,Math.ceil((wxDue-now)/1000));
    if (wxAck && now>wxAck) {
      wxAck=0; wxError="Radio did not confirm the refresh. Check Conditions on the radio.";
    }
    const running=wxAck || (sharedWx && sharedWx.busy);
    const failed=wxError || (sharedWx && sharedWx.failed);
    show("reload",!!sharedWx);
    el("reload").disabled=!!(running || wait || !sharedWx || !ready() || inTx() || busy() || document.hidden);
    write("reload",running?"Refreshing on radio…":wait?"Refresh in "+Math.floor(wait/60)+":"+pad(wait%60):
      inTx()?"Refresh in RX":"Refresh on radio");
    el("cache-state").dataset.warn=failed?"1":"0";
    write("cache-state",running?"Fetching the shared forecast…":wxError ||
      (failed?"No answer. Check the radio’s internet connection."+(weather?" Last forecast retained.":""):
      cacheLoading?"Reading radio forecast…":cacheFailed?"Couldn’t read the radio’s saved forecast.":
      !weather?"No forecast saved. Local reception still updates.":
      wxChecked && D.age(weather,Date.now()).old?"The latest bulletin from the radio is still stale.":""));
    write("refresh-info",sharedWx?"Shared with Propagation on the radio. Refresh uses the radio’s internet connection.":
      "Refresh on the radio in Propagation → Conditions. This firmware only shares the saved forecast.");
  }
  function refreshWx() {
    if (!sharedWx || sharedWx.busy || wxAck || ticks()<wxDue || !ready() || inTx() || busy() || document.hidden) return;
    if (auth.role==="view") { askAccess(); return; }
    // A non-RF request, permitted for an operator without transferring radio control.
    wxError=""; wxAck=ticks()+5000;
    if (!radio.send("conditions refresh")) { wxAck=0; wxError="No link to the radio."; }
    refreshUi();
  }
  function bandIndex(hz) {
    const n = parseInt(AppWall.band(hz),10);
    return D.GROUP_BANDS.findIndex(g => g.includes(n));
  }
  function rating(n,value) { n.textContent = value || "—"; n.dataset.grade = value || ""; }
  function drawStats() {
    lastStats = ticks();
    const d = weather, age = D.age(d,Date.now()), a = activity.read(lastStats);
    const group = state ? bandIndex(state.freq) : -1;
    const metres=state?parseInt(AppWall.band(state.freq),10):0;
    const pair = d && group>=0 ? d.ratings[group] : [];
    const stale = age.old;
    write("heard",a.calls); write("cq-count"," · " + a.cqs + " CQ");
    write("rx-count",a.calls); write("rx-cq",a.cqs);
    write("rx-snr",a.median == null ? "—" : (a.median > 0 ? "+" : "") + a.median);
    rating(el("day"),pair[0]); rating(el("night"),pair[1]);
    show("ratings",!!(pair[0] || pair[1]));
    write("age",group < 0 && state ? "No forecast" : !d ? (cacheLoading ? "Loading" : "No forecast") :
      stale ? "Stale" : pair[0] || pair[1] ? "" : "No rating");
    el("ratings").classList.toggle("stale",stale);
    el("conditions").title = "Band conditions · Day " + (pair[0] || "—") + " · Night " + (pair[1] || "—") + " · " + age.label;
    el("conditions").setAttribute("aria-label",el("conditions").title);
    write("solar",d ? "SFI " + (d.sfi ?? "—") + "   K " + (d.k ?? "—") : "");
    if (!sheet.open || display !== "propagation") return;
    write("local-title",[state && AppWall.band(state.freq), "Heard here in the past 5 min"].filter(Boolean).join(" · "));
    write("calls",a.calls); write("cqs",a.cqs); write("median",a.median == null ? "—" : (a.median > 0 ? "+" : "") + a.median + " dB");
    const far = a.far;
    write("furthest",a.decodes + " decodes since tuning or connecting, up to 5 min." +
      (far ? " Furthest heard · " + far.call + " · " + (far.mi ? Math.round(far.km*0.621371) + " mi" : far.km + " km") : ""));
    const body = el("forecast").querySelector("tbody");
    body.textContent = "";
    D.GROUP_BANDS.forEach((g,i)=>{
      const tr=document.createElement("tr"); tr.classList.toggle("current",g.includes(metres));
      const label=document.createElement("td");label.textContent=g.join("–")+" m";tr.append(label);
      for(const value of (d ? d.ratings[i] : [null,null])){
        const td=document.createElement("td");rating(td,value);tr.append(td);
      }
      body.append(tr);
    });
    el("fresh").dataset.old=stale?"1":"0";
    write("fresh",d ? (stale ? "Stale · " : "") + age.label : "Unavailable");
    write("indices",d ? ["SFI","SSN","A","K"].map(k => k + " " + (d[k.toLowerCase()] ?? "—")).join("   ·   ") : "");
    const stamp=D.forecastTime(d);
    const source="Radio · N0NBH / HamQSL";
    write("source",!d?"":source+(stamp ? " · "+new Date(stamp).toISOString().slice(0,16).replace("T"," ")+" UTC" : ""));
    refreshUi();
  }
  function bandSnapshot(){
    return [state && state.freq,ft8 && ft8.proto,reason("choose"),busy()].join("|");
  }
  function drawBands() {
    const list = D.presets(rows,ft8 && ft8.proto), out = el("presets");
    drawBands.snapshot = bandSnapshot();
    out.textContent = "";
    write("preset-note",reason("choose") || (list.length ? "Select a " + PROTOS[ft8.proto] + " preset from this radio." :
      "No stored presets available. Use the arrows beside the dial."));
    list.forEach(function(p) {
      const current = state && state.freq === p.hz, button = document.createElement("button");
      const b = document.createElement("b"), detail = document.createElement("span");
      b.textContent = AppWall.band(p.hz) || p.label || "Custom";
      detail.textContent = D.mhz(p.hz) + " MHz";
      button.title = p.label; button.append(b,detail);
      button.setAttribute("aria-pressed",String(!!current));
      button.disabled = !!(current || reason() || busy());
      button.onclick = function() {
        const route = D.path(D.presets(rows,ft8.proto),state.freq,p.hz);
        if (!busy() && route.length) { sheet.close(); trip.start(route,Math.sign(p.hz-state.freq),ticks()); render(); }
      };
      out.append(button);
    });
  }

  // A setting is never optimistic. Wait for a state or app frame and let an error cancel the wait.
  function request(cmd, label, check, rf) {
    if (busy() || !act(cmd,rf)) return false;
    stopReadback=lastResult="";
    const arming = !!rf && (cmd==="ft8 txcall" || cmd==="ft8 cq" || cmd==="ft8 cqrun" || cmd.startsWith("ft8 reply "));
    pending = {label:label, check:check, arming, until:ticks()+3500};
    status(label + " · waiting for radio"); render(); return true;
  }
  function acknowledge(fromState=false) {
    if(pending && pending.tune){enabledForTune(fromState);return;}
    if (!pending || !ft8 || !state) return;
    if (pending.check()) {
      if(pending.stop){
        stopReadback="RX · TX off · queue empty";
        status(stopReadback);
      }else if(pending.station){
        lastResult="Queued · "+pending.station;
        status(lastResult);
      }else status(pending.label + " · confirmed");
      pending=null;
    }
    else if (ticks() > pending.until) { status(pending.label + " unconfirmed. Check the radio.",true); pending = null; }
  }
  function tone(hz) {
    if (!ft8 || !ft8.open || inTx() || !Number.isInteger(hz) || hz === ft8.txf) return;
    const before = ft8.txf;
    request("ft8 txfreq " + hz,"TX tone",() => ft8.txf !== before);
  }
  // A control request is separate from the action that brought it up.
  // Never queue a band key, reply, CQ, arm or tune across a change of control.
  const accessKeys=new Set(["bands","band-up","band-dn","quick-atu","b-open","b-mode","less","more",
    "b-up","b-dn","b-hold","b-atu","b-tune","start-tune","b-tx","b-cq","b-cqrun","b-auto","answer","b-stop"]);
  let askedOwner=null;
  function missingAccess(){
    return !!(ready() && !document.hidden && radio && (auth.role==="view" || radio.can()));
  }
  function askAccess(){
    if(!missingAccess()) return false;
    if(inTx()){
      status("Waiting for RX to take control.",true);
      return true;
    }
    selected=null;
    if(auth.role==="view"){
      if(sheet.open) sheet.close();
      radio.pair();
    } else {
      if (wire.prepareTakeover()) return true;
      askedOwner=auth.ctl;
      const who=askedOwner.who==="local"?"The radio’s front panel":askedOwner.who==="tci"?"A TCI client":
        askedOwner.who==="wfview"?"A wfview client":askedOwner.name?"Browser “"+askedOwner.name+"”":"Another browser";
      write("take-info",who+" has control. Switch to this device?");
      openSheet("takeover");
    }
    return true;
  }
  function sameOwner(){
    return missingAccess() && auth.role!=="view" && !inTx() && !!askedOwner &&
      !auth.ctl.mine && auth.ctl.who!=="none" && auth.ctl.who===askedOwner.who && auth.ctl.name===askedOwner.name;
  }
  function control(id,fn) {
    el(id).onclick=function(){
      if(this.disabled) return;
      if(accessKeys.has(id) && askAccess()) return;
      fn();
    };
  }
  control("take-cancel",()=>sheet.close());
  control("take-action",()=>{
    if(!sheet.open || display!=="takeover" || !sameOwner()) {sheet.close();return;}
    sheet.close(); askedOwner=null;
    status("Requesting control…");
    if(!radio.take()) status("Control unavailable. Check the radio.",true);
  });

  function toggle(id,cmd,key,label,rf) {
    control(id,function() {
      if (!ft8 || !ft8.open || (inTx() && key !== "tx")) return;
      /* Auto is Gatherer's button while that is selected, as on the radio: it takes the selection or the run off */
      if (key === "auto" && ft8.gatherer) { request("ft8 gatherer 0","Gatherer off",() => !ft8.gatherer); return; }
      if (key === "cq" && ft8.gatherer) label = ft8.gathering ? "End run" : "Gatherer run";
      const before = !!ft8[key];
      request("ft8 "+cmd,label,() => !!ft8[key] !== before,rf && !before);
    });
  }
  function power(dir) {
    if (busy() || !allowed() || powerBlocked()) return;
    const next = Math.max(1,Math.min(cap, Math.round(state.pwr*10) + dir*5));
    // Only the FT8-specific command checks RX and the digital cap at execution.
    const command = ft8.digmax === undefined ? "set pwr " : "ft8 power ";
    request(command + next,"Power",() => Math.round(state.pwr*10) === next);
  }
  function stopTask() {
    if (!online || stalled || !ft8 || !ft8.open) return "";
    // Keep an immediate stop available while an explicit arm request awaits its acknowledgement.
    if (ft8.sending || ft8.tx || (wire.keyed && !state?.tune) || (pending && (pending.arming || pending.stop))) return "Stop";
    if (ft8.next || ft8.cq) return "Clear";
    if (trip.busy() || (pending && pending.tune)) return "Cancel";
    return "";
  }
  function stop() {
    wire.cancel();
    const task = stopTask();
    if (!task) return;
    if (sheet.open) sheet.close();
    if (task === "Cancel") {
      if (pending && pending.tune) cancelEnable();
      else {trip.cancel();status("Remaining band changes cancelled");}
      render();return;
    }
    const moving = trip.busy();
    trip.cancel(); pending = null;
    // Do not wait for a meter or a previous request to stop FT8. The radio still checks control.
    if (!online || stalled || !radio || !auth || auth.role === "view" || !wire.sendStop()) {
      status("Stop unconfirmed. Check the radio now.",true); return;
    }
    // The protocol reports state, not per-command ACKs. Require a *new*
    // disarmed app snapshot followed by measured RX. A meter by itself
    // cannot acknowledge a rapid CQ/Stop pair while the old state is idle.
    const serial=ft8Serial;
    let after=rxFrames;
    stopReadback=lastResult="";
    pending = {label:task==="Clear" ? "Clear queue" : "FT8 Stop",stop:true,
      observe:()=>{after=rxFrames;},
      check:()=>ft8Serial>serial && rxFrames>after && ft8.open && !ft8.tx && !ft8.cq && !ft8.cqrun &&
        !ft8.next && !inTx() && wire.fresh() && ready(), until:ticks()+3500};
    // A rapid start/stop can fall between two radio snapshots. Ask once
    // for current readback in that case, never repeat the Stop itself.
    const attempt=pending;
    setTimeout(()=>{if(pending===attempt && ft8Serial===serial && !document.hidden)
      wire.resample();},650);
    status(task==="Clear" ? "Clearing queue…" : moving ? "Band switch cancelled · Stop requested" : "Stop requested · waiting for RX");
    render();
  }
  function releaseTune() {
    if (!tuneTimer) return;
    clearTimeout(tuneTimer); tuneTimer = null;
    if (!radio.send("key ATU 0")) status("ATU release unconfirmed. Check the radio.",true);
  }
  function abort() {
    endHold();
    trip.cancel(); pending = null; releaseTune(); tuningAt = 0;
  }
  function atuKnown(){
    return !!(state && [0,1,true,false].includes(state.atu));
  }
  function switchATU(){
    if (busy() || reason() || !atuKnown()) return;
    const want = !state.atu;
    request("set atu " + Number(want),"ATU",() => atuKnown() && !!state.atu === want);
  }
  function tuneAllowed() {
    return !reason() && transmitOK() && D.tuneState(state, ft8);
  }
  function tuneOK(){return !busy() && tuneAllowed();}
  function dialSnapshot(){
    return {rev:revision,hz:state.freq,mode:state.mode,proto:ft8.proto};
  }
  function sameDial(plan){
    return !!(plan && state && ft8 && revision===plan.rev && state.freq===plan.hz &&
      state.mode===plan.mode && ft8.proto===plan.proto);
  }
  function sendTune(plan){
    if (!sameDial(plan) || !tuneOK() || !state.atu) return;
    if (!act("key ATU 1",true)) return;
    // Use the radio panel's native long ATU keypress, not an external tune carrier.
    tuningAt=ticks();tuneTimer=setTimeout(releaseTune,1200);
    status("ATU requested · watch the radio for TX"); render();
  }
  function beginTune(plan){
    if (!sameDial(plan) || !tuneOK()) return;
    if (sheet.open) sheet.close();
    if (state.atu) {sendTune(plan);return;}
    if (!act("set atu 1")) return;
    pending={label:"ATU on",tune:plan,until:ticks()+2200};
    status("Enabling ATU · waiting for radio"); render();
  }
  function cancelEnable(){
    if(!pending || !pending.tune)return;
    pending=null; status("Tune cancelled · check ATU on the radio");
  }
  function enabledForTune(fromState){
    const plan=pending.tune;
    if(!sameDial(plan) || !tuneAllowed() || ticks()>=pending.until || sheet.open){
      cancelEnable();return;
    }
    // A cached setting, a timer, or a late acknowledgment can never initiate RF.
    if(!fromState || !state.atu)return;
    pending=null; sendTune(plan);
  }
  let matchPlan=null,hold=null;
  const HOLD_MS=1000;
  function endHold(){
    if(!hold)return;
    const h=hold;hold=null;
    clearTimeout(h.notice);clearTimeout(h.full);
    h.button.classList.remove("atu-hold","atu-ready");
    if (h.button.hasPointerCapture?.(h.id))h.button.releasePointerCapture(h.id);
    if(h.modal)write("atu-tip","");
    if(h.message && el("st").textContent===h.message)status("");
    return h;
  }
  function holdValid(h){
    return !h.button.disabled && !document.hidden && !busy() && sameDial(h.plan) &&
      sheet.open===h.modal && (!sheet.open || display==="options") &&
      atuKnown() && !!state.atu===h.wasOn && !inTx();
  }
  function reportHold(h,message){
    h.message=message; status(message);
    if(h.modal)write("atu-tip",message);
  }
  function bindATU(id){
    const b=el(id);
    control(id,switchATU);
    b.title="Tap to switch ATU. Hold 1 s and release to tune (transmits RF).";
    b.setAttribute("aria-description",b.title);
    let suppress=false, suppressUntil=0;
    // Let a normal tap use the standard guarded action. A hold, interrupted
    // press or drag must never fall through into a second on/off command.
    b.addEventListener("click",e=>{
      if(suppress && (e.detail || e.pointerType || ticks()<suppressUntil)){
        e.preventDefault();e.stopImmediatePropagation();
      }
    },true);
    b.addEventListener("keydown",e=>{if(!hold && (e.key==="Enter" || e.key===" "))suppress=false;});
    b.addEventListener("contextmenu",e=>e.preventDefault());
    b.addEventListener("pointerdown",e=>{
      suppress=true;suppressUntil=ticks()+800;
      if(e.button!==0 || e.isPrimary===false || hold || b.disabled || !ready() || busy() || !atuKnown())return;
      const h=hold={button:b,id:e.pointerId,x:e.clientX,y:e.clientY,plan:dialSnapshot(),start:ticks(),
        modal:sheet.open,wasOn:!!state.atu,eligible:tuneOK(),owner:missingAccess()};
      try{b.setPointerCapture(e.pointerId);}catch(_){}
      if(h.eligible)b.classList.add("atu-hold");
      h.notice=setTimeout(()=>{
        if(hold!==h)return;
        reportHold(h,h.eligible ? "Hold to tune · transmits RF" : h.owner ? "Take control to tune" :
          ft8 && (ft8.tx || ft8.auto) ? "Turn off TX and Auto to tune" : "Tuning unavailable");
      },300);
      h.full=setTimeout(()=>{
        if(hold!==h || !h.eligible)return;
        b.classList.add("atu-ready");reportHold(h,"Release to tune · transmits RF");
      },HOLD_MS);
    });
    function inside(e){
      const r=b.getBoundingClientRect();
      return e.clientX>=r.left && e.clientX<=r.right && e.clientY>=r.top && e.clientY<=r.bottom &&
        Math.hypot(e.clientX-hold.x,e.clientY-hold.y)<16;
    }
    b.addEventListener("pointermove",e=>{
      if(hold && hold.id===e.pointerId && !inside(e))endHold();
    });
    for(const ev of ["pointercancel","lostpointercapture"])b.addEventListener(ev,e=>{
      if(hold && hold.id===e.pointerId)endHold();
    });
    b.addEventListener("pointerup",e=>{
      suppressUntil=ticks()+800;
      if(!hold || hold.button!==b || hold.id!==e.pointerId)return;
      const within=inside(e), h=endHold(), elapsed=ticks()-h.start;
      if(!within || !holdValid(h))return;
      if(elapsed<400){suppress=false;return;}
      if(elapsed<HOLD_MS || elapsed>8000){status("Tune cancelled");return;}
      if(h.owner){askAccess();return;}
      if(!h.eligible || !tuneOK()){
        status(ft8 && (ft8.tx || ft8.auto) ? "Turn off TX and Auto to tune" : "Tuning unavailable");return;
      }
      beginTune(h.plan);
    });
  }
  document.addEventListener("pointerdown",e=>{
    if(hold && hold.id!==e.pointerId)endHold();
  },true);
  window.addEventListener("blur",()=>{endHold();cancelEnable();});
  bindATU("b-atu");bindATU("quick-atu");
  control("b-tune",()=>{
    if(!tuneOK())return;
    matchPlan=dialSnapshot();
    write("match-freq","Tune on "+D.mhz(state.freq)+" MHz?");
    openSheet("match");
  });
  control("start-tune",()=>{
    if(sheet.open && display==="match")beginTune(matchPlan);
  });
  control("less",() => power(-1)); control("more",() => power(1));
  control("b-dn",() => tone(ft8.txf-10)); control("b-up",() => tone(ft8.txf+10));
  control("b-open",function() {
    if (!allowed() || !ft8 || inTx() || otherApp() || (ft8.open && reason())) return;
    const open = !ft8.open;
    request(open ? "ft8 open" : "ft8 close",open ? "Open app" : "Close app",() => !!ft8.open === open);
  });
  control("b-mode",function() {
    if (reason()) return;
    const proto = ft8.proto;
    request("ft8 mode","Mode",() => ft8.proto !== proto);
  });
  toggle("b-hold","hold","hold","Hold");
  toggle("b-tx","txcall","tx","TX arm",true);
  toggle("b-cq","cq","cq","CQ",true);
  control("b-cqrun",() => {
    // When repeating, ft8_control routes this button straight to Stop, even during TX.
    if (ft8?.open && !ft8.cq && ft8.cqrun === 0)
      request("ft8 cqrun","Repeat CQ",() => !!ft8.cqrun,true);
  });
  toggle("b-auto","auto","auto","Auto",true);
  control("b-stop",stop);
  const stationKey=value=>String(value||"").trim().toUpperCase().replace(/^<([^>]+)>$/,"$1");
  function replyTarget(){
    return stationKey((ft8?.next||"").trim().split(/\s+/)[0]);
  }
  function submitReply(item) {
    if (!item || !wire.review(item) || !transmitOK() || inTx() || busy() ||
        !wire.fresh() || !ft8.open || state.app!==PROTOS[ft8.proto]) return false;
    const target=stationKey(item.call), serial=ft8Serial;
    if(!target || !/^[A-Z0-9/]{3,20}$/.test(target)){
      status("Select a decode with a callsign",true);return false;
    }
    const sent=request("ft8 reply "+item.id,"Reply",() => ft8Serial>serial &&
      ft8.open && ft8.tx && !ft8.cq && replyTarget()===target,true);
    if(sent)pending.station=target;
    return sent;
  }
  control("answer",function() {
    if (!sheet.open || display!=="reply") return;
    if (!validSelection()) return;
    const row = selected.row;
    if (submitReply({id:row.id, rev:selected.rev, expires:row.expires, call:row.c})) sheet.close();
  });
  function step(dir) {
    if (busy() || reason()) return;
    const target = D.presets(rows,ft8.proto).filter(p => (p.hz-state.freq)*dir > 0);
    const p = dir > 0 ? target[0] : target[target.length-1];
    if (!p && D.presets(rows,ft8.proto).length) { status("No further presets in this direction"); return; }
    trip.start(p ? [p.hz] : [],dir,ticks()); render();
  }
  control("band-dn",() => step(-1)); control("band-up",() => step(1));
  const titles = {"report-filters":"Filter reports",takeover:"Take control",options:"Radio controls",choose:"Switch band",propagation:"Band conditions","display-settings":"Display",
                  pairing:"Connection",reply:"Reply to station",steps:"Queue & retries",match:"Run ATU"};
  function openSheet(name) {
    display = name;
    Object.keys(titles).forEach(id => show(id,id === name));
    write("heading",titles[name]);
    if (!sheet.open) sheet.showModal();
    sheet.scrollTop = 0;
    if (name === "choose") { drawBands(); loadPresets(); }
    if (name === "propagation") { drawStats(); readCache(); }
    if (name === "steps") showTx(ft8);
    if (name === "options") { adifResult=""; adifWarning=false; }
    render();
  }
  control("dismiss",() => sheet.close());
  sheet.addEventListener("click",e => { if (e.target === sheet) {
    const rect = sheet.getBoundingClientRect();
    if (e.clientX < rect.left || e.clientX > rect.right || e.clientY < rect.top || e.clientY > rect.bottom) sheet.close();
  }});
  sheet.addEventListener("close",() => { if (!sheet.open) { display = ""; selected = null; } });
  el("ses").addEventListener("click",function(e) {
    if (e.target.closest("button")) sheet.close();
  },true);
  for (const [id,name] of Object.entries({connection:"pairing",access:"pairing",conditions:"propagation",bands:"choose",
                                        settings:"options","b-tone":"options",sequence:"steps","queue-info":"steps","retry-settings":"steps","rx-stats":"propagation",
                                        "display-btn":"display-settings"})) control(id,() => openSheet(name));
  control("reload",refreshWx);
  for (const n of D.RETRIES) {
    const button=document.createElement("button");
    button.textContent=String(n);
    button.setAttribute("aria-label",n+" sends per message");
    button.onclick=()=>{
      if (button.disabled || !ready() || !ft8.open || ft8.hound || ft8.maxrep===n ||
          !Number.isInteger(ft8.maxrep) || inTx() || busy() || document.hidden || askAccess()) return;
      request("ft8 retries "+n,"Retries",()=>ft8.open && ft8.maxrep===n);
    };
    el("retry-choices").append(button);
  }
  function retryControls(open,frozen) {
    const max=open && Number.isInteger(ft8.maxrep) ? ft8.maxrep : null;
    write("retry-settings",max==null?"Sequence ›":max+" sends ›");
    if (!sheet.open || display!=="steps") return;
    write("retry-count",max==null?"—":String(max));
    show("retry-choices",max!=null);
    Array.from(el("retry-choices").children).forEach((button,i)=>{
      const selected=max===D.RETRIES[i];
      button.setAttribute("aria-pressed",String(selected));
      button.disabled=frozen || !open || !!ft8.hound || max==null || selected;
    });
    write("retry-note",!open?"Open the digital app to change retries.":max==null?
      "Set Retries on the radio in FT8 → page 2.":ft8.hound?"Hound uses its own timeout.":
      inTx()?"Wait for RX to change retries.":pending && pending.label==="Retries"?"Waiting for the radio…":
      "Includes the first send. Changes apply to new messages.");
  }
  function options() {
    const live = ready(), open = live && !!ft8.open, tx = inTx(), changing = busy();
    const ask=missingAccess() && !tx && !changing, canTx=transmitOK();
    const frozen=(!allowed() && !ask) || !open || changing || tx || !wire.fresh();
    retryControls(open,frozen);
    if (sheet.open && display==="options") adifControls();
    const noDial=frozen || !!D.blocked(state,ft8,live,tx) || document.hidden;
    if (sheet.open && display==="takeover" && !sameOwner()) sheet.close();
    for (const id of ["band-up","band-dn","b-mode"]) el(id).disabled = noDial;
    const known=live && atuKnown(), atu=known && !!state.atu;
    const val=known ? (atu ? "On" : "Off") : "—";
    for (const id of ["quick-atu","b-atu"]) {
      el(id).disabled=noDial || !known;
      if(known) pressed(id,atu); else el(id).removeAttribute("aria-pressed");
    }
    write("atu-value",val);
    write("b-atu","ATU "+(known ? val.toLowerCase() : val));
    el("b-open").disabled = (!allowed() && !ask) || tx || changing || otherApp() || (open && noDial);
    el("b-hold").disabled = el("b-up").disabled = el("b-dn").disabled = frozen;
    const noPower=frozen || powerBlocked();
    el("less").disabled = noPower || !cap || state.pwr <= 0.1;
    el("more").disabled = noPower || !cap || Math.round(state.pwr*10) >= cap;
    el("start-tune").disabled=!tuneOK() || !sameDial(matchPlan);
    el("b-tune").disabled=!(tuneOK() || (ask && !noDial && !ft8.tx && !ft8.auto));
    const task=stopTask(), stopKey=el("b-stop");
    stopKey.disabled=!task;
    if (stopKey.dataset.task !== task) {
      stopKey.dataset.task=task;
      write("stop-label",task || "Stop");
      stopKey.title=task==="Cancel" ? (pending && pending.tune ? "Cancel ATU start" : "Cancel remaining band changes") : task==="Clear" ? "Clear queued message and CQ" :
        task==="Stop" ? "End transmission and disarm FT8" : open ? "TX off" : "Stop unavailable";
    }
    const repeating = !!(ft8?.open && ft8.cqrun);
    const cq = !!(open && ft8.cq && !repeating);
    const gatherer = !!(open && ft8.gatherer), gathering = gatherer && !!ft8.gathering;
    const lockedTx = frozen || (!canTx && !ask);
    function txButton(id,on,disabled) {
      pressed(id,on);
      el(id).disabled = disabled ?? (on ? frozen : lockedTx);
    }
    txButton("b-tx",open && ft8.tx);
    txButton("b-auto",open && (ft8.auto || gatherer));
    txButton("b-cq",cq,repeating || (cq ? frozen : lockedTx));
    txButton("b-cqrun",repeating,repeating ? !task : lockedTx || cq);
    show("b-cqrun",ft8?.cqrun != null && (ft8.proto === 0 || ft8.proto === 1) && !ft8.gatherer && !ft8.hound);
    write("b-cqrun",repeating ? "Stop CQ" : "Repeat CQ");
    el("b-cqrun").title = repeating ? "Stop repeating CQ and disarm TX" : "Keep calling CQ until stopped";
    write("b-tx",open && ft8.tx ? (phone.matches ? "Armed" : "TX armed") : "Arm TX");
    write("b-cq",gathering ? "End run" : gatherer ? "Start run" : cq ? "CQ on" : "Call CQ");
    el("b-cq").title = gathering ? "Stop Gatherer and disarm TX" : gatherer ? "Start a Gatherer run: CQ, contact, CQ again" : "";
    write("b-auto",gatherer ? "Gatherer" : "Auto");
    el("b-auto").title = gathering ? "Stop Gatherer and disarm TX" : gatherer ? "Deselect Gatherer" : "";
    const mode = ft8 ? PROTOS[ft8.proto] : "FT8";
    write("mode",mode); write("b-mode",mode); write("b-open",ft8 && ft8.open ? "Close" : "Open");
    write("v-txf",open ? ft8.txf : "—"); write("tone",open ? "TX " + ft8.txf + " Hz" : "");
    write("config",live && !open ? (otherApp() ? "Busy" : "Open") : live ? state.pwr.toFixed(1) + " W" : "Radio");
    const access = !live ? "Offline" : auth.role === "view" ? "Pair" : radio.can() ? (wire.autoLabel?.() || "Take control") :
      !auth.tx ? "RX only" : auth.ctl.mine ? "In control" : "Ready";
    write("role",access); el("connection").title = access + " · Pairing and control";
    el("connection").dataset.ok = allowed() ? "1" : "0";
    el("connection").setAttribute("aria-label",access+". Connection and pairing");
    const locked=tx?"Wait for RX":changing?"Waiting for radio":!live?"Waiting for radio data":
      !open?"Open the digital app":D.blocked(state,ft8,live,tx,"choose").replace("close this panel and tap ","tap ");
    for(const id of ["band-up","band-dn","quick-atu","less","more","b-mode","b-tune","b-open","b-tx"]){
      const b=el(id);
      if(!b.dataset.originalTitle)b.dataset.originalTitle=b.title||" ";
      const help=(!b.disabled ? "" : locked || (id==="more" || id==="less" ? "Power limit" :
        id==="b-tune" ? "Turn off TX and Auto to tune" : !canTx ? "Check TX permission and callsign" : ""));
      const title=help || b.dataset.originalTitle.trim();
      if(b.title!==title)b.title=title;
    }
    if (!sheet.open) return;
    write("v-tone",open ? ft8.txf + " Hz" : "—");
    pressed("b-hold",open && ft8.hold); write("b-hold",open && ft8.hold ? "On" : "Off");
    write("set-power",live ? state.pwr.toFixed(1) + " W" : "—");
    write("limit",cap ? "Set up to " + (cap/10).toFixed(1) + " W in 0.5 W steps." : "Waiting for the radio’s power limit.");
    write("lock-reason",reason("options") || (!canTx ? "Check callsign and TX permission." :
      ft8.tx || ft8.auto ? "Turn off TX and Auto before running the tuner." : ""));
    write("rights",live ? (auth.tx ? "TX permission granted" : "No TX permission") + (ft8.nocall ? " · Set a station callsign on the radio." : "") : "Radio link unavailable");
    el("answer").disabled = frozen || !canTx || !validSelection();
    if (display === "reply") write("reply-hint",!validSelection() ? "Decode expired or station updated. Select it again." : !canTx ? "Check TX permission and callsign." :
      ft8.next ? "This reply replaces the queue and arms TX." : "Replying arms TX for the next available slot.");
    write("notice",el("st").classList.contains("error") || pending ? radio.shown() : "");
  }
  control("power-mode",()=>{
    const m=meter.read(ticks());
    if (!ready() || !m.last || inTx() || !m.peak) return;
    medianPower=!medianPower;
    prefs.set("lastPower",medianPower?"median":"peak");
    readings(m);
  });
  control("swr-mode",()=>{
    const m=meter.read(ticks());
    if (!ready() || !m.last || inTx() || !m.swrStats) return;
    medianSWR=!medianSWR;
    prefs.set("lastSWR",medianSWR?"median":"peak");
    readings(m);
  });
  function readings(m) {
    const sample = m.last && !medianPower ? m.peak : m.sample;
    const mode = medianPower ? "Median" : "Peak";
    const choose = el("power-mode");
    choose.disabled=!(m.last && m.peak && !inTx());
    if (!choose.disabled) {
      choose.setAttribute("aria-label","Last TX "+mode.toLowerCase()+" "+sample.watts.toFixed(1)+" watts. Show "+(medianPower?"peak":"median"));
    }
    show("last-readout",!!(m.last && sample));
    if(m.last && sample){
      write("last-readout","Last TX · "+m.peak.watts.toFixed(1)+" W peak · "+m.sample.watts.toFixed(1)+" W median · "+
        m.count+(m.count===1?" positive reading":" positive readings"));
    }
    write("power-label",m.last ? mode : "");
    write("power-abbr",m.last ? (medianPower?"Med":"Pk") : "");
    write("meter-label",!m.fresh ? "—" : m.last ? "Last TX" : m.tx ? "Live" : "TX");
    write("watts",sample ? sample.watts.toFixed(1)+" W" : "—");
    const stats=m.last ? m.swrStats : null;
    const value=m.last ? (stats ? (medianSWR ? stats.median : stats.peak) : null) : (sample ? sample.swr : null);
    const swrButton=el("swr-mode");
    swrButton.disabled=!(stats && !inTx());
    const swrMode=medianSWR?"Median":"Peak";
    write("swr-label",stats ? swrMode : "");
    write("swr-abbr",stats ? (medianSWR?"Med":"Pk") : "");
    if (stats) swrButton.setAttribute("aria-label","Last TX SWR "+swrMode.toLowerCase()+" "+value.toFixed(2)+". Show "+(medianSWR?"peak":"median"));
    write("swr",value===null ? "—" : value.toFixed(2));
    show("sheet-tx",!!m.tx);
    if (m.tx) write("sheet-tx","TX · " + el("watts").textContent + " · SWR " + el("swr").textContent);
    const swr = value || 0;
    el("swr").dataset.level = swr >= 3 ? "bad" : swr >= 2 ? "warn" : "";
    el("swr-bar").style.width = Math.min(100,Math.max(0,(swr-1)*33.33)) + "%";
    el("power-bar").style.width = (sample && cap ? Math.min(100,sample.watts*1000/cap) : 0) + "%";
  }
  function render() {
    if(hold && (!holdValid(hold) || (hold.eligible && !tuneOK())))endHold();
    if(pending && pending.tune && (!sameDial(pending.tune) || !tuneAllowed() || sheet.open))cancelEnable();
    const now = ticks(), m = meter.read(now), f = ft8, live = ready(), open = live && f.open;
    const transmitting = live && (wire.keyed || m.tx || !!state.tx), sending = open && f.sending;
    if(stopReadback && (!live || transmitting || sending || f.tx || f.next || f.cq)){
      if(radio?.shown()===stopReadback)status("");
      stopReadback="";
    }
    if(lastResult && (!live || !f.tx || lastResult!=="Queued · "+replyTarget())){
      if(radio?.shown()===lastResult)status("");
      lastResult="";
    }
    const msg = open ? (f.next || "").replace(/^CQ_/,"CQ ") : "";
    const queue = !!(msg && f.tx), onAir = transmitting && sending;
    if (!open || sending || transmitting) wire.hush?.();
    if (onAir && !liveTx) { txEdges.unshift(radioNow()); txEdges.length = Math.min(txEdges.length,16); }
    if (!!onAir !== liveTx) { liveTx = !!onAir; if (!liveTx) lastTxMsg = ""; overlay(); }
    if (live && inTx() && sheet.open && ["match","reply","choose"].includes(display)) sheet.close();
    const hz = live && state.freq;
    write("freq",hz ? D.mhz(hz) : "—"); write("band",hz && AppWall.band(hz) || "—");
    el("bands").classList.toggle("precise",el("freq").textContent.length > 6);
    el("strip").classList.toggle("monitor",!!(open && !transmitting && !sending && !m.last));
    const label = !live ? (!online || stalled ? "OFFLINE" : "NO DATA") : transmitting ? "TX ACTIVE" :
      sending ? "TX START" : !open ? "APP CLOSED" : queue ? "TX QUEUED" : "RECEIVING";
    write("air",label);
    const mode = !live ? "off" : transmitting ? "tx" : sending || queue ? "queued" : open ? "rx" : "off";
    if (el("console").dataset.state !== mode) el("console").dataset.state = mode;
    write("air-detail",!live ? "TX unknown" : transmitting ? (onAir ? PROTOS[f.proto] + " · " + f.txf + " Hz" : "Radio TX") :
      !open ? (otherApp() ? "Radio busy" : "Tap FT8") : m.db != null ? Math.round(m.db) + " dBm" : "—");
    readings(!live ? {fresh:false} : (transmitting || sending) && !m.tx ? {fresh:true,tx:false} : m);
    const slot = open && f.slot || 15000, utc = radioNow(), phase = utc % slot;
    const odd = Math.floor(utc / slot) % 2;
    $("#slots .slot-a").toggleClass("active", !!open && !odd);
    $("#slots .slot-b").toggleClass("active", !!open && !!odd);
    const due = queue && f.in >= 0 && !sending && !transmitting;
    const left = due ? Math.max(0,f.in - (now-ft8At)) : slot-phase;
    write("timer",due ? "To TX" : "Slot");
    write("seconds",open ? Math.ceil(left/1000) + "s" : "—");
    el("progress").style.transform = "scaleX(" + (open ? phase/slot : 0) + ")";
    write("utc",hms(utc));
    const q=D.queueInfo(open ? f : null);
    write("attempts",!open || (transmitting && !onAir) ? "" : q.detail);
    write("stage",!live ? "Link unavailable" : transmitting ? onAir ? "On air" : "Radio transmitting" :
      !open ? "Digital app" : sending ? "TX start" : msg ? "1 queued" :
      !f.tx ? (f.cq ? "TX off · CQ on" : f.qso ? "TX off · QSO" : "TX off") :
      f.cq ? "Armed · CQ" : f.hound ? "Armed · Hound" : f.qso ? "Armed · QSO" :
      f.auto ? "Armed · Auto" : "Armed · idle");
    write("next",!live ? "Check the radio for TX" : transmitting ? onAir ? lastTxMsg || msg || "FT8" : "Check radio" :
      !allowed() && !msg ? (auth.role === "view" ? "Pair to operate" : (wire.autoLabel?.() || "Take control to operate")) :
      !open ? (otherApp() ? "Close the other app on the radio first" : "Tap the mode, then Open") : f.nocall ? "Set callsign on the radio" : msg || (f.qso ? "Waiting for reply" : f.logged && f.logged_s >= 0 && f.logged_s < 90 ? "Logged · " + f.logged :
      f.auto ? (f.tx ? "Auto reply enabled" : "Listening · Auto on") : "Listening for calls"));
    el("led-wf").classList.toggle("off",!open || Date.now()-wf.last > 5000);
    options();
    if (sheet.open && display === "propagation") refreshUi();
    if (sheet.open && display === "choose" && bandSnapshot() !== drawBands.snapshot) drawBands();
    if (!lastStats || now-lastStats > 5000) drawStats();
  }

  function newFt8() {
    ft8Serial++;
    cap = D.powerLimit(scale, ft8.digmax);
    if(pending?.stop)pending.observe();
    const f = ft8;
    ft8At = ticks();
    if (newFt8.proto !== f.proto || newFt8.open !== f.open) {
      newFt8.proto = f.proto; newFt8.open = f.open; resetDial();
      logDirty=true; drawLog();
    }
    if (!f.open) wf.closed("Open the digital app in Radio controls");
    if (f.next && !/^CQ[ _]/.test(f.next)) focus(f.next.split(" ")[0]);
    else if (dx && (!f.qso || f.cq)) {
      if(map.hl===dx)map.hl="";
      focus("");
    }
    const log=observeLog(f,ft8At);
    if (log.live) {
      freshContact(f);
      note("QSO logged · " + f.logged,"logged");
    }
    if (log.changed || log.ended) requestLogCheck();
    if (sheet.open && display === "steps") showTx(f);
    trip.tick(ticks()); acknowledge(); render();
  }
  function newState(s) {
    // The shared forecast can arrive before the first dial after reconnecting.
    if (!state) lastStats=0;
    const changed = state && (state.freq !== s.freq || state.mode !== s.mode);
    state = s;
    if (changed) resetDial();
    meter.key(!!s.tx);
    if (s.tx && tuningAt) { tuningAt = 0; status("Radio reports TX"); }
    trip.tick(ticks()); acknowledge(true); render();
  }
  function disconnect() {
    wire.silence?.();
    stopReadback=lastResult=""; abort(); online = false; auth = state = ft8 = scale = cap = null; meter.reset();
    sharedWx=null; wxDue=wxAck=0; wxError=""; wxChecked=false;
    if (sheet.open) sheet.close();
    resetDial(); render();
  }
  // On shorter phones leave room for a full decode list. A saved tab still takes priority.
  if (innerHeight <= 680 && innerWidth <= 760 && innerHeight > innerWidth) {
    el("m-wf").classList.remove("show"); el("m-none").classList.add("show");
    el("wall").classList.add("list-only");
    document.querySelector('[data-t="m-wf"]').setAttribute("aria-selected","false");
    document.querySelector('[data-t="m-none"]').setAttribute("aria-selected","true");
  }
  const hello = [];
  const streamCommand = on => on ? "ft8 wf 1" : "ft8 wf 0";
  let streaming = false;
  function syncChart() {
    const id = phone.matches ? Object.keys(charts).find(k => el(k).classList.contains("show")) || "m-none" : desktopChart;
    const [label,icon] = id==="both" ? ["Waterfall and map","panes"] : charts[id];
    show("view-both",!phone.matches);
    write("view-name",phone.matches ? label : "Display");
    el("view-symbol").setAttribute("href","#ft-"+icon);
    el("display-btn").setAttribute("aria-label",label+". Change display and text size");
    el("display-btn").title=label+" · Display settings";
    for (const b of document.querySelectorAll("#view-choices button[data-chart]")) b.setAttribute("aria-pressed",String(b.dataset.chart === id));
    el("wall").dataset.chart = id;
    const want = visiblePane("m-wf");
    if (online && radio && streaming !== want && radio.send(streamCommand(want))) {
      streaming = want;
      if(!want && wf.rowT.length){
        for(const t of wfPauses)if(!wf.rowT.includes(t))wfPauses.delete(t);
        wfPauses.add(wf.rowT[0]);
      }
    }
    if (want) overlay();
    if (visiblePane("m-map")) map.draw();
  }
  function displayPrefs() {
    el("console").classList.toggle("large",large);
    el("console").classList.toggle("tall-wf",tall);
    pressed("tall-wf",tall); write("tall-wf",tall?"On":"Off");
    pressed("text-size",large); write("text-size",large ? "On" : "Off");
    write("tone-hint",tapTone ? "Click to set TX tone" : "Click tuning off");
    pressed("tap-tone",tapTone); write("tap-tone",tapTone ? "On" : "Off");
  }
  AppWall.tabs("ft8",function(id) { if (charts[id]) syncChart(); else syncFeed(); });
  bindRules();syncChart();displayPrefs();syncFeed();
  for (const b of document.querySelectorAll("#view-choices button[data-chart]")) b.onclick = function() {
    const id=this.dataset.chart;
    if (phone.matches) {
      if (!charts[id]) return;
      document.querySelector('[data-t="'+id+'"]').click();
    } else {
      desktopChart=id;
      prefs.set("desktopChart",id);
      syncChart();
    }
    sheet.close();
  };
  for (const b of document.querySelectorAll("[data-feed]")) b.onclick = function() {
    const f=this.dataset.feed;
    if(f==="all" && this.getAttribute("aria-pressed")==="true"){
      openSheet("report-filters");return;
    }
    if (phone.matches) document.querySelector(f==="qso" ? '[data-t="m-rx"]' : '[data-t="m-dec"]').click();
    chooseLog(f==="finished");
  };
  control("tall-wf",()=>{tall=!tall;prefs.set("tall",Number(tall));displayPrefs();});
  control("text-size",() => { large=!large; prefs.set("large",Number(large)); displayPrefs(); });
  control("tap-tone",() => { tapTone=!tapTone; prefs.set("tap",Number(tapTone)); displayPrefs(); });
  control("clear-phone",() => { el("b-clear").click(); sheet.close(); });
  // One toolbar for both layouts. The wide view keeps the QSO pane beside the reports.
  const header = document.querySelector("header"), menu = document.createElement("button");
  if (header.querySelector(".brand small")) {
    header.querySelector(".brand small").textContent = MYCALL;
    const clock = document.createElement("span");
    clock.id="mobile-utc";
    const utcLabel=document.createElement("small"), clockValue=document.createElement("span");
    utcLabel.textContent="UTC"; clock.append(clockValue,utcLabel);
    function clockTick(){clockValue.textContent=hms(radioNow());}
    clockTick();setInterval(clockTick,1000);
    header.querySelector(".bar").insertBefore(clock,header.querySelector("nav"));
  }
  menu.id = "ft-menu"; menu.type = "button"; menu.textContent = "Menu";
  menu.setAttribute("aria-expanded","false");
  menu.onclick = () => menu.setAttribute("aria-expanded",String(header.classList.toggle("expanded")));
  function closeMenu() {
    header.classList.remove("expanded"); menu.setAttribute("aria-expanded","false");
  }
  document.addEventListener("pointerdown",e => { if (!header.contains(e.target) && header.classList.contains("expanded")) closeMenu(); });
  document.addEventListener("keydown",e => { if (e.key==="Escape") closeMenu(); });
  header.querySelector(".bar").insertBefore(menu,header.querySelector("nav"));
  const bar=header.querySelector(".bar"), nav=el("phone-nav");
  bar.insertBefore(el("conditions"),bar.querySelector(".brand"));
  bar.querySelector(".brand").after(el("ft8-sound"));
  function placeTools() {
    el("console").classList.toggle("desktop",!phone.matches);
    if (phone.matches) {
      if (showingLog && !el("m-dec").classList.contains("show")) document.querySelector('[data-t="m-dec"]').click();
      el("wall").prepend(nav);
      nav.after(el("latest"));
      nav.append(el("connection"));
      el("feed-qso").append(el("feed-replies"));
    } else {
      el("b-clear").before(nav);
      el("dec").after(el("latest"));
      el("sequence").after(el("connection"));
      el("qso-heading").append(el("feed-replies"));
    }
    syncChart();
    syncFeed();
  }
  placeTools();
  phone.addEventListener("change",()=>{
    closeMenu();
    placeTools();
    if (activeLog()) drawLog();
    render();
  });
  radio = AppWall.connect({
    hello:hello,
    bindSession(link, session) { bindFt8Control(link, session, wire); },
    onOpen:function() {
      disconnect(); online = true; stalled = false; replay = true; skew = 0; lastId = 0;
      observeLog=D.logWatcher(); wasFresh = false; logDirty=true; logDue=0;
      streaming = visiblePane("m-wf");
      hello[0] = streamCommand(streaming);
      loadPresets(); nextCache = 0;
    },
    onClose:disconnect,
    onStall:function(on) {
      stalled = on;
      if (on) wire.silence?.();
      if (on) { abort(); meter.reset(); if (sheet.open) sheet.close(); }
      else syncChart();
      render();
    },
    onError:function(msg) {
      abort();
      if (wxAck && /^(conditions|view only)/.test(msg)) {
        wxAck=0; wxError="The radio declined the refresh. Check RX and pairing.";
      }
      if (/^(view only|controlled by|session revoked)/.test(msg) && sheet.open &&
          !(el("auto-control")?.checked && /^controlled by the radio/.test(msg)))sheet.close();
    },
    onAccess:function(role,tx,ctl) {
      const lostTX = auth && auth.tx && !tx;
      const lostControl = role === "view" || (!ctl.mine && (ctl.who !== "none" || auth?.ctl.mine));
      auth = {role,tx,ctl};
      if (lostControl && !pending?.stop) abort();
      if(lostTX){endHold();cancelEnable();}
      if (((lostControl && !wire.follow?.()) || lostTX) && sheet.open && ["choose","reply","match"].includes(display)) sheet.close();
      render();
    },
    onText:function(head,body) {
      if (head === "ft8") { ft8 = JSON.parse(body); newFt8(); }
      else if (head === "state") { newState(JSON.parse(body)); }
      else if (head === "conditions") conditionsUpdate(JSON.parse(body));
      else if (head === "ft8r") addRow(JSON.parse(body));
      else if (head === "pwrmax") {
        scale = /^\d+$/.test(body) ? Number(body) : null;
        cap = D.powerLimit(scale, ft8?.digmax);
      }
      else if (meter.frame(head,body,ticks())) {
        // panel_app_history runs after the two initial snapshots and before the next panel meter.
        // This boundary also holds on slow Wi-Fi. A timer would misclassify delayed history as live.
        if (state && ft8) replay = false;
        if (head === "m") {
          rxFrames++;
          if(pending?.stop){acknowledge();if(!pending)render();}
        }
        if (head === "t" && trip.busy()) trip.cancel("TX started. Band change cancelled.");
        if (head === "t" || !wasFresh || liveTx) render();
      }
    },
    onBinary:function(buf) { if (ft8 && ft8.open && streaming && visiblePane("m-wf")) wf.row(buf); }
  });

  function arrangeConsole() {
    // Keep Stop in the active focus scope, even when the session uses its
    // own pairing overlay. Session rebuilds .sbox, so never put Stop inside it.
    const stopKey = el("b-stop"), dock = stopKey.parentElement, close = el("dismiss");
    const titleBar = close.parentElement;
    let popup;
    function placeStop() {
      const target = sheet.open ? titleBar : popup?.isConnected && !popup.hidden ? popup : dock;
      if (stopKey.parentElement === target) return;
      if (target === titleBar) close.before(stopKey);
      else target.append(stopKey);
    }
    const popupVisible = new MutationObserver(placeStop);
    function findPopup() {
      const found = document.querySelector("body > .spop");
      if (popup === found) return;
      popupVisible.disconnect();
      popup = found;
      if (popup) popupVisible.observe(popup, {attributes:true, attributeFilter:["hidden"]});
      placeStop();
    }
    new MutationObserver(findPopup).observe(document.body,{childList:true});
    new MutationObserver(placeStop).observe(sheet,{attributes:true, attributeFilter:["open"]});
    findPopup();
    placeStop();
  }
  arrangeConsole();
  // Optional receive-only monitor. Web Audio is unlocked by the speaker
  // tap itself, before the first network request (also on mobile Safari).
  // No background subscription, saved opt-in, microphone or TX commands.
  function receiveSound(button) {
    if(!button)return;
    const start="audio_samplerate:24000;audio_stream_sample_type:int16;audio_stream_channels:1;audio_stream_samples:512;audio_start:0;";
    let ctx=null, stream=null, deadline=0, version=0, at=0, played=0, timer=0;
    const sources=new Set();
    function paint(mode,title){
      button.dataset.audio=mode;
      button.setAttribute("aria-pressed",String(mode!=="off"));
      button.setAttribute("aria-label",title);
      button.title=title;
    }
    function flush(){
      for(const src of sources){
        src.onended=null;
        try{src.stop();src.disconnect();}catch(_){}
      }
      sources.clear();at=0;
    }
    function close(message){
      version++;
      clearInterval(timer);timer=0;flush();played=0;
      const link=stream, c=ctx;stream=ctx=null;
      if(link){
        if(link.up)link.send("audio_stop:0;");
        link.close();
      }
      if(c){
        c.onstatechange=null;
        try{c.close().catch(()=>{});}catch(_){}
      }
      paint("off","Listen to FT8 receive audio");
      if(message && !pending && !el("st").classList.contains("error"))status(message,true);
    }
    const receiving=()=>ready() && ft8.open && !inTx() && wire.fresh() && !document.hidden;
    function binary(bytes){
      if(!ctx || !receiving() || ctx.state!=="running" || bytes.byteLength<64)return;
      const h=new DataView(bytes), u=i=>h.getUint32(i,true);
      const rate=u(4),fmt=u(8),n=u(20),ch=u(28)||1;
      if(u(0)!==0 || u(24)!==1 || (fmt!==0 && fmt!==3) || ch>2 ||
         rate<8000 || rate>96000 || !n || n%ch || n>16384 ||
         bytes.byteLength<64+n*(fmt===3?4:2))return;
      const frames=n/ch;
      const t=ctx.currentTime;
      // Bound the playout buffer. Never drain old radio audio after a stall.
      if(at>t+.32 || sources.size>32)flush();
      if(at<t+.008)at=t+.075;
      const b=ctx.createBuffer(1,frames,rate), samples=b.getChannelData(0);
      if(fmt===0){
        const pcm=new Int16Array(bytes,64,n);
        for(let i=0;i<frames;i++)samples[i]=pcm[i*ch]/32768;
      }else{
        const pcm=new Float32Array(bytes,64,n);
        for(let i=0;i<frames;i++)samples[i]=Number.isFinite(pcm[i*ch])? Math.max(-1,Math.min(1,pcm[i*ch])):0;
      }
      const node=ctx.createBufferSource();
      node.buffer=b;node.connect(ctx.destination);
      node.onended=()=>{sources.delete(node);node.disconnect();};
      sources.add(node);node.start(at);at+=b.duration;played=ticks();
      if(button.dataset.audio!=="on")paint("on","Mute FT8 receive audio");
    }
    function begin(){
      if(ctx){close();return;}
      if(!online || stalled || !ft8?.open){status("Open FT8 on the radio to listen");return;}
      const Audio=window.AudioContext||window.webkitAudioContext;
      if(!Audio){status("Audio unavailable in this browser",true);return;}
      const id=++version;
      const fail=()=>{if(version===id)close("Audio unavailable. Tap the speaker to retry.");};
      paint("connecting","Connecting to radio audio. Tap to mute.");
      try{
        ctx=new Audio();
        ctx.onstatechange=()=>{
          if(id===version && (ctx.state==="interrupted" || ctx.state==="closed"))fail();
        };
        const resumed=ctx.resume();
        if(resumed?.catch)resumed.catch(fail);
      }catch(_){fail();return;}
      deadline=ticks()+5500;
      timer=setInterval(()=>{
        if(id!==version)return;
        if(!online || stalled || document.hidden || !ft8?.open){close();return;}
        if(!receiving()){flush();deadline=ticks()+4500;return;}
        if(ticks()>deadline && (!played || ticks()-played>4200))
          close("No receive audio. Check TCI on the radio.");
      },350);
      $.get("/api/remote").then(conf=>{
        if(id!==version)return;
        const secure=location.protocol==="https:",port=Number(conf?.tci_port);
        if(!conf?.tci_enabled || (!secure && (!Number.isInteger(port)||port<1||port>65535))){
          close("Sound needs TCI enabled on the radio.");return;
        }
        const url=secure?"wss://"+location.host+"/ws/tci":"ws://"+location.hostname+":"+port+"/";
        const channel=stream=RadioLink.create({
          url:()=>url, ping:null,
          onOpen(){
            if(id!==version)return;
            // An authenticated HTTPS relay requires its key first. LAN
            // receive is read-only and needs no additional pairing.
            const token=secure && RadioSession.token();
            if(token && !channel.send("auth:"+token+";"))return fail();
            if(!channel.send(start))fail();
          },
          onBinary(bytes){
            if(id!==version)return;
            try{binary(bytes);}catch(_){fail();}
          },
          onClose(){
            if(id!==version)return;
            flush();
            paint("connecting","Reconnecting audio. Tap to mute.");
          }
        });
        channel.connect();
      },fail);
    }
    button.onclick=begin;
    wire.hush=flush;
    wire.silence=()=>{if(ctx)close();};
    for(const ev of ["pagehide","offline"])window.addEventListener(ev,wire.silence);
    document.addEventListener("visibilitychange",()=>{if(document.hidden)wire.silence();});
    paint("off","Listen to FT8 receive audio");
  }
  receiveSound(el("ft8-sound"));


  function leave() {
    wire.cancel();endHold();cancelEnable();
    trip.cancel("Band change cancelled while away");
    releaseTune();
    if (sheet.open && ["choose","reply","match","takeover"].includes(display)) sheet.close();
  }
  document.addEventListener("visibilitychange",function() {
    if (document.hidden) leave();
    else { checkLogDay(); expireRows(); meter.reset(); render(); loadPresets(); logDirty=true; nextCache=0; }
    syncChart();
  });
  window.addEventListener("pagehide",leave);
  window.addEventListener("offline",leave);
  // One line for notes at the controls, permanent errors until superseded by the radio or a new request.
  let noteTimer;
  new MutationObserver(function() {
    const st = el("st");
    st.classList.toggle("access-notice",/^(Control taken|A TCI client took control|Control released|controlled by )/i.test(st.textContent));
    clearTimeout(noteTimer);
    if (st.textContent === "Connected") { status(""); return; }
    if (st.textContent && !st.classList.contains("error")) {
      noteTimer = setTimeout(function() { if (!trip.busy() && !pending) status(""); },3200);
    }
  }).observe(el("st"),{childList:true});
  setInterval(function() {
    const now = ticks();
    if (wasFresh && !ready()) { if(!pending?.stop)abort(); if (sheet.open && display !== "pairing") sheet.close(); }
    wasFresh = ready(); expireRows();
    if (!document.hidden) { checkLogDay(); if (wasFresh) refreshLog(); }
    if (wasFresh && nextCache === 0 && !cacheLoading) readCache();
    if (tuningAt && now - tuningAt > 5500) {
      tuningAt = 0; status("No tuner TX confirmed. Check the radio.",true);
    }
    trip.tick(now); acknowledge(); render();
  },200);
  setInterval(function() { nextCache=0; },300000);
  if (typeof ResizeObserver !== "undefined") {
    const resize = new ResizeObserver(function() { overlay(); if (visiblePane("m-map")) map.draw(); });
    resize.observe(el("wfb"));
    resize.observe(el("map"));
  }
  render();
}
