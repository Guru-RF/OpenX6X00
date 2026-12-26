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
  const phonePrefs = {
    get(key, fallback) { try { return localStorage.getItem("ft8.phone."+key) ?? fallback; } catch (_) { return fallback; } },
    set(key, value) { try { localStorage.setItem("ft8.phone."+key,value); } catch (_) {} }
  };
  let medianSWR=phonePrefs.get("lastSWR","peak")==="median";
  let medianPower=phonePrefs.get("lastPower","peak")==="median";
  let tall=phonePrefs.get("tall","0")==="1";
  let large = phonePrefs.get("large","0") === "1", tapTone = phonePrefs.get("tap","1") === "1";
  const visiblePane = id => !document.hidden && (!phone.matches || document.getElementById(id).classList.contains("show"));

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

  const el = id => document.getElementById(id);
  const D = Ft8Desk, meter = D.meter(), activity = D.activity(), sheet = el("sheet");
  let online = false, stalled = false, auth = null, cap = null, rows = [], weather = null;
  let liveTx = false, txEdges = [], pending = null, tuneTimer = null, tuningAt = 0, rxFrames = 0;
  let lastId = 0, selected = null, revision = 0, display = "", lastTxMsg = "";
  let cacheFailed = false, cacheLoading = false, filter = "all", lastStats = 0;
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
  function ready() { return !!(online && !stalled && state && ft8 && auth && meter.read(ticks()).fresh); }
  function inTx() { return !!(state && (state.tx || state.tune) || ft8 && ft8.sending || meter.read(ticks()).tx); }
  function allowed() { return !!(ready() && auth.role !== "view" && radio && !radio.can()); }
  function transmitOK() { return !!(allowed() && auth.tx && !ft8.nocall); }
  function reason(panel) {
    return D.blocked(state,ft8,ready(),inTx(),panel) || radio.can() || (auth.role === "view" ? "Pair this browser to operate" : "") ||
      (document.hidden ? "Page in background" : "");
  }
  function busy() { return !!(trip.busy() || pending || tuneTimer || tuningAt); }
  function act(s, rf) {
    if (!ready() || document.hidden) { status("Waiting for live radio data",true); return false; }
    if (auth.role === "view") { status("Pair this browser to operate",true); return false; }
    if (rf && !transmitOK()) { status("Check callsign and TX permission",true); return false; }
    if (!radio.act(s)) return false;
    return true;
  }
  const trip = D.navigator({
    check:() => ({hz:state && state.freq, proto:ft8 && ft8.proto, reason:reason()}),
    act:act, report:status
  });
  const wf = AppWall.waterfall({now:radioNow, mobile:()=>phone.matches, draw:marks, click:function(hz) {
    if (phone.matches && !tapTone) { status("Tap tuning is off in Display"); return; }
    if (askAccess() || !allowed() || !ft8.open || inTx() || busy()) return;
    tone(Math.round((hz - WIDTHS[ft8.proto]/2) / 5) * 5);
  }});
  function overlay() { if (visiblePane("m-wf")) wf.redraw(); }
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
    write("repeats",[f && f.hound ? "Hound" : "", msg && f.tx && f.rep > 0 ? "Repeats left · " + f.rep : "",
      msg && !f.tx ? "TX off" : ""].filter(Boolean).join(" · "));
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
  const currentList = () => el("m-rx").classList.contains("show") ? history : dec;
  // Filters are browser preferences, entirely separate from the decoder and logbook.
  const rules={worked:phonePrefs.get("hideWorked","0")==="1", cq:phonePrefs.get("cqOnly","0")==="1",
    limit:phonePrefs.get("useSNR","0")==="1", floor:Number(phonePrefs.get("minSNR","-15"))};
  if(!Number.isInteger(rules.floor) || rules.floor < -30 || rules.floor > 20)rules.floor=-15;
  const filtering=()=>rules.worked || rules.cq || rules.limit;
  // The radio supplies a worked flag on CQ decodes. Use the logbook too for ordinary messages.
  let workedCalls=new Set();
  function applyRule(row) {
    const worked = rules.worked && (row.classList.contains("worked") || workedCalls.has(D.baseCall(row.dataset.call)));
    const match = D.matches(rules, worked, row.classList.contains("cq"), Number(row.dataset.snr));
    row.classList.toggle("filtered-out", phone.matches && !match);
  }
  function recheckRows(){
    for(const row of dec.querySelectorAll(".message"))applyRule(row);
    for(const row of held.get(dec))applyRule(row);
    refreshLists();
  }
  function reflectRules(){
    const active=filtering(), tag=el("feed-all");
    tag.dataset.active=active ? "1" : "0";
    tag.title=active ? "All · filters on" : "All · no filters";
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
    phonePrefs.set("hideWorked",Number(rules.worked));
    phonePrefs.set("cqOnly",Number(rules.cq));
    phonePrefs.set("useSNR",Number(rules.limit));
    phonePrefs.set("minSNR",rules.floor);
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
      if(long && valid && phone.matches && !document.hidden && !sheet.open)openSheet("report-filters");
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
  const activeLog=()=>phone.matches && showingLog && el("m-dec").classList.contains("show");
  const utcDay=(ms=radioNow())=>new Date(ms).toISOString().slice(0,10).replace(/-/g,"");
  function checkLogDay(){
    const today=utcDay();
    if(contactDay===today)return;
    contactDay=today; saved=[]; recent=[]; haveLog=false;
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
  function freshContact(f){
    // Use only an actual save notification. Decodes and outgoing 73s are not log entries.
    checkLogDay();
    const ms=radioNow()-f.logged_s*1000;
    const entry=loggedContact({call:f.logged,mode:logMode(),qso_date:utcDay(ms),
      time_on:hms(ms).replace(/:/g,""),band:state ? AppWall.band(state.freq) : ""});
    if(entry && !saved.some(c=>D.sameContact(c,entry)) && !recent.some(c=>D.sameContact(c,entry))){
      recent.push(entry);workedCalls.add(D.baseCall(entry.call));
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
    if(!phone.matches || document.hidden || !ready() || inTx() || busy() || readingLog ||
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
          if(c)byKey.set([c.call,c.mode,c.sec,c.band].join("|"),c);
        }
        saved=Array.from(byKey.values());
        recent=recent.filter(entry=>!saved.some(c=>D.sameContact(c,entry)));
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
    if (qso) unread = false;
    for (const b of document.querySelectorAll("[data-feed]")) pressed(b.id,b.dataset.feed === (activeLog() ? "finished" : qso ? "qso" : filter));
    const received = dec.querySelectorAll(".message").length;
    const total = phone.matches && filtering() ? dec.querySelectorAll(".message:not(.filtered-out)").length : received;
    write("filter-count",total+" of "+received+" reports visible");
    el("feed-all").setAttribute("aria-label","All, "+total+" reports, "+(filtering()?"filters on":"no filters")+". Tap when selected to filter.");
    write("feed-total",total > 99 ? "99+" : total);
    const replies=history.querySelectorAll(".message,.note").length;
    write("feed-replies",replies > 99 ? "99+" : replies);
    el("feed-qso").classList.toggle("unread",unread);
    pressed("pause-list",paused);
    el("pause-list").setAttribute("aria-label",paused ? "Resume incoming rows" : "Pause incoming rows");
    el("pause-mark").setAttribute("href",paused ? "#ft-play" : "#ft-pause");
    const count=held.get(list).filter(row => qso || (!row.classList.contains("filtered-out") && (filter === "all" || row.classList.contains(filter)))).length;
    show("latest",phone.matches && !activeLog() && (paused || count || list.scrollTop > 24));
    write("latest",paused ? "Resume" + (count ? " · " + count + " new" : "") : count ? "↑ " + count + " new" : "↑ Latest");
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
      if (!phone.matches || activeLog() || list !== currentList() || paused) return;
      if (list.scrollTop <= 1 && held.get(list).length) { flush(list); refreshLists(); }
      else if (!held.get(list).length) show("latest",list.scrollTop > 24);
    },{passive:true});
  }
  el("latest").onclick = resumeLists;
  el("pause-list").onclick = function() {
    if (paused) resumeLists();
    else { paused=true; syncFeed(); }
  };
  function resetDial() {
    revision++;
    paused = unread = false;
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
    wf.reset("Waiting for audio from the radio");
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
    const n = dec.querySelectorAll(".message:not(.filtered-out)" + (filter === "all" ? "" : "." + filter)).length;
    const rx = history.querySelectorAll(".message,.note").length;
    write("n-dec",n); write("n-rx",rx);
    show("dec-empty",!n); show("rx-empty",!rx);
    write("dec-empty",phone.matches && filtering() && dec.querySelector(".message") ? "No matches. Tap All to change filters." : filter === "all" ? "Waiting for decodes on this frequency" : "No matching CQ calls yet");
    syncFeed();
  }
  let updateLists = false;
  function insert(list, row) {
    if(list===dec)applyRule(row);
    if (list === history && row.classList.contains("t4") && !row.classList.contains("past")) unread=true;
    if (phone.matches && (paused || list.scrollTop > 1 || held.get(list).length)) {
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
  function reviewReply(r, fromMap) {
    if (!valid(r)) { status("This decode has expired. Select a newer one.",true); return; }
    if (askAccess() || !allowed()) return;
    if (inTx() || !ft8.open || busy()) { status("Wait for the radio to return to RX",true); return; }
    selected = {row:r, rev:revision, fromMap};
    write("reply-text",r.msg);
    write("reply-info",[details(r),snr(r.snr)+" dB",r.f+" Hz",r.w ? "Worked before" : ""].filter(Boolean).join(" · "));
    write("answer","Reply to " + r.c + " & arm TX");
    openSheet("reply");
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
      row.addEventListener("click",() => reviewReply(r, false));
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
    lastId = r.id;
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
    if (!past && r.t === 1) { const call = /with (\S+)/i.exec(msg); if (call) focus(call[1]); }
    if (!past && r.t === 5) lastTxMsg = msg;
    if (!past && (r.t === 4 || r.t === 5) && /(?:^|\s)(?:73|RR73)\s*$/.test(msg)) requestLogCheck();
    if (r.t >= 2 && r.t <= 4) {
      r.msg = msg;
      r.expires = ticks() + 300000;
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
  $(".filters button").on("click",function() {
    if (!paused) flush(dec);
    filter = this.dataset.filter; dec.dataset.filter = filter;
    $(".filters button").attr("aria-pressed","false"); this.setAttribute("aria-pressed","true");
    dec.scrollTop = 0; refreshLists();
  });
  el("b-clear").onclick = function() {
    held.get(dec).length = 0;
    dec.querySelectorAll(".message").forEach(row => row.remove());
    slot = ""; slotCount = 0; write("slotn","Listening"); refreshLists();
  };

  // Same-origin reads only. Age means the time since the radio fetched the file.
  function readRadio(url, dataType, ok, fail) {
    $.ajax({url:url, dataType:dataType, cache:false, timeout:7000, success:ok, error:fail});
  }
  function loadPresets() {
    readRadio("/api/digital_modes","json",function(data) {
      rows = Array.isArray(data) ? data : [];
      if (sheet.open && display === "choose") drawBands();
    },function() { rows = []; if (sheet.open && display === "choose") drawBands(); });
  }
  // The radio's own file remains read-only. Only a deliberate tap can contact MFH.
  const sourceURL="https://www.mapforham.com/hf-propagation/data/solar.json";
  const wxBands=[160,80,60,40,30,20,17,15,12,10,6];
  const bandPair=r=>r && ["Good","Fair","Poor"].includes(r.day) &&
    ["Good","Fair","Poor"].includes(r.night) ? [r.day,r.night] : null;
  let radioWx=null, netWx=null, netBusy=false, netNote="", netFail=false, lastTry=0;
  function parseOnline(raw) {
    if (typeof raw!=="string" || raw.length>32768) return null;
    let j;
    try {j=JSON.parse(raw);} catch(_){return null;}
    if (!j || typeof j.updated!=="string" || !/^\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d(\.\d+)?(Z|[+-]\d\d:\d\d)$/.test(j.updated)
        || !Array.isArray(j.bands) || j.bands.length!==4) return null;
    const fetched=Date.parse(j.updated);
    if (!Number.isFinite(fetched) || fetched<1577836800000 || fetched>Date.now()+60000) return null;
    const ratings=D.GROUPS.map(name=>bandPair(j.bands.find(v=>v && v.name===name)));
    if (ratings.some(r=>!r)) return null;
    const detail={};
    if (Array.isArray(j.bands_detail) && j.bands_detail.length<=32) {
      for (const r of j.bands_detail) if (bandPair(r) && wxBands.includes(r.band_m)) detail[r.band_m]=bandPair(r);
    }
    const metric=(v,max)=>Number.isFinite(v) && v>=0 && v<=max ? Math.round(v) : null;
    return {fetched,ratings,detail,online:true,sfi:metric(j.solar_flux,1000),ssn:metric(j.sunspots,2000),
      k:metric(j.k_index,9),a:metric(j.a_index,1000)};
  }
  netWx=parseOnline(phonePrefs.get("wx",""));
  function chooseWx(){
    // Compare the actual feed time with the radio's fetch time. A stale network result
    // must not replace a more recent forecast or appear fresh just because we read it.
    const validRadio=radioWx && radioWx.fetched>0 && radioWx.fetched<=Date.now()+60000;
    weather=netWx && (!validRadio || netWx.fetched>=radioWx.fetched) ? netWx : radioWx;
  }
  chooseWx();
  function readCache() {
    if (cacheLoading || inTx() || document.hidden || !ready() || ticks()<nextCache) return;
    cacheLoading=true;
    function done(text) {
      const parsed=typeof text==="string" && text.length<=8192 ? D.forecast(text) : null;
      cacheFailed=!(parsed && (parsed.ratings.some(pair=>pair.some(Boolean)) || parsed.sfi!=null || parsed.k!=null));
      if (!cacheFailed) radioWx=parsed;
      nextCache=ticks()+10000;
      cacheLoading=false; chooseWx(); drawStats();
    }
    readRadio("/files/conditions.txt","text",done,()=>done(null));
  }
  function waitWx(){
    const saved=Number(phonePrefs.get("wx-last","0")), now=Date.now();
    const last=Math.max(lastTry<=now?lastTry:0,saved<=now?saved:0);
    return Math.max(0,Math.ceil((last+300000-now)/1000));
  }
  function refreshUi(){
    const wait=waitWx();
    el("reload").disabled=netBusy || wait>0;
    write("reload",netBusy?"Updating…":wait?"Refresh in "+Math.floor(wait/60)+":"+pad(wait%60):"Refresh forecast");
    el("cache-state").dataset.warn=netFail?"1":"0";
    write("cache-state",netBusy?"Checking the online forecast…":netNote ||
      (!weather && cacheLoading?"Reading radio forecast…":!weather?"No forecast saved. Local reception still updates.":
      cacheFailed && !weather.online?"Radio cache unavailable. Showing the previous forecast.":""));
  }
  async function refreshWx(){
    if (netBusy || waitWx() || document.hidden) return;
    if (navigator.onLine===false) {
      netFail=true; netNote="Phone offline. Connect to the internet to refresh."; refreshUi(); return;
    }
    netBusy=true; netNote=""; netFail=false;
    lastTry=Date.now(); phonePrefs.set("wx-last",String(lastTry));
    const ctl=new AbortController(), timer=setTimeout(()=>ctl.abort(),9000);
    refreshUi();
    try {
      const res=await fetch(sourceURL,{mode:"cors",cache:"no-store",credentials:"omit",referrerPolicy:"no-referrer",
        redirect:"error",signal:ctl.signal});
      if(!res.ok || Number(res.headers.get("content-length"))>32768) throw Error("unavailable");
      const raw=await res.text(), next=parseOnline(raw);
      if(!next) throw Error("invalid");
      const newer=!netWx || next.fetched>=netWx.fetched;
      if(newer) {netWx=next; phonePrefs.set("wx",raw);}
      chooseWx();
      netFail=D.age(weather,Date.now()).old;
      netNote=netFail?"The source still reports old data. Check its UTC time.":
        weather!==next?"Kept the newer forecast.":"Forecast updated on this device.";
    } catch(e) {
      netFail=true;
      netNote=(e.message==="invalid"?"Invalid forecast.":"Online refresh failed. Check phone internet.")+
        (weather?" Kept previous data.":" Local reception is still available.");
    } finally {clearTimeout(timer);netBusy=false;drawStats();}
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
    const exact=d && d.detail && d.detail[metres];
    const pair = exact || (d && group>=0 ? d.ratings[group] : []);
    const stale = age.old;
    write("heard",a.calls); write("cq-count"," · " + a.cqs + " CQ");
    write("rx-count",a.calls); write("rx-cq",a.cqs);
    write("rx-snr",a.median == null ? "—" : (a.median > 0 ? "+" : "") + a.median);
    rating(el("day"),pair[0]); rating(el("night"),pair[1]);
    show("ratings",!!(pair[0] || pair[1]));
    write("age",!exact && group < 0 && state ? "No forecast" : !d ? (cacheLoading ? "Loading" : "No forecast") :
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
    const full=d && d.online && wxBands.every(n=>d.detail[n]);
    const forecastRows=full ? wxBands.map(n=>[n]) : D.GROUP_BANDS;
    forecastRows.forEach((g,i)=>{
      const tr=document.createElement("tr"); tr.classList.toggle("current",g.includes(metres));
      const label=document.createElement("td");label.textContent=g.join("–")+" m";tr.append(label);
      for(const value of (full ? d.detail[g[0]] : d ? d.ratings[i] : [null,null])){
        const td=document.createElement("td");rating(td,value);tr.append(td);
      }
      body.append(tr);
    });
    el("fresh").dataset.old=stale?"1":"0";
    write("fresh",d ? (stale ? "Stale · " : "") + age.label : "Unavailable");
    write("indices",d ? ["SFI","SSN","A","K"].map(k => k + " " + (d[k.toLowerCase()] ?? "—")).join("   ·   ") : "");
    write("source",!d?"":d.online ? "Map for HAM · "+new Date(d.fetched).toISOString().slice(0,16).replace("T"," ")+" UTC":
      "Radio cache · N0NBH / HamQSL"+(d.updated?" · "+d.updated:""));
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
    if (busy() || !act(cmd,rf)) return;
    const arming = !!rf && (cmd==="ft8 txcall" || cmd==="ft8 cq" || cmd.startsWith("ft8 reply "));
    pending = {label:label, check:check, arming, until:ticks()+3500};
    status(label + " · waiting for radio"); render();
  }
  function acknowledge(fromState=false) {
    if(pending && pending.tune){enabledForTune(fromState);return;}
    if (!pending || !ft8 || !state) return;
    if (pending.check()) { status(pending.label + " · confirmed"); pending = null; }
    else if (ticks() > pending.until) { status(pending.label + " unconfirmed. Check the radio.",true); pending = null; }
  }
  function tone(hz) {
    if (!ft8 || !ft8.open || inTx() || !Number.isInteger(hz) || hz === ft8.txf) return;
    const before = ft8.txf;
    request("ft8 txfreq " + hz,"TX tone",() => ft8.txf !== before);
  }
  // A control request is separate from the action that brought it up.
  // Never queue a band change, reply, CQ, arm or tune across a change of control.
  const accessKeys=new Set(["bands","band-up","band-dn","quick-atu","b-open","b-mode","less","more",
    "b-up","b-dn","b-hold","b-atu","b-tune","start-tune","b-tx","b-cq","b-auto","answer","b-stop"]);
  let askedOwner=null;
  function missingAccess(){
    return !!(ready() && !document.hidden && radio && (auth.role==="view" || radio.can()));
  }
  function askAccess(){
    if(!missingAccess()) return false;
    if(inTx()){
      status("Control cannot move during TX. Use the radio to stop.",true);
      return true;
    }
    selected=null;
    if(auth.role==="view"){
      if(sheet.open) sheet.close();
      radio.pair();
    } else {
      askedOwner=auth.ctl;
      const who=askedOwner.who==="local"?"The radio’s front panel":askedOwner.who==="tci"?"A TCI client":
        askedOwner.name?"Browser “"+askedOwner.name+"”":"Another browser";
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
      const before = !!ft8[key];
      request("ft8 "+cmd,label,() => !!ft8[key] !== before,rf && !before);
    });
  }
  function power(dir) {
    if (reason() || !cap) return;
    const next = Math.max(1,Math.min(cap, Math.round(state.pwr*10) + dir*5));
    request("set pwr " + next,"Power",() => Math.round(state.pwr*10) === next);
  }
  function stopTask() {
    if (!online || stalled || !ft8 || !ft8.open) return "";
    // Keep an immediate stop available while an explicit arm request awaits its acknowledgement.
    if (ft8.sending || ft8.tx || (pending && pending.arming)) return "Stop";
    if (ft8.next || ft8.cq) return "Clear";
    if (trip.busy() || (pending && pending.tune)) return "Cancel";
    return "";
  }
  function stop() {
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
    if (!online || stalled || !radio || !auth || auth.role === "view" || !radio.act("ft8 stop")) {
      status("Stop unconfirmed. Check the radio now.",true); return;
    }
    const before = rxFrames;
    pending = {label:task==="Clear" ? "Clear queue" : "FT8 Stop",check:() => rxFrames > before && !ft8.sending && !ft8.cq && !ft8.tx &&
      !ft8.next && !state.tx && !meter.read(ticks()).tx, until:ticks()+3500};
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
  toggle("b-auto","auto","auto","Auto",true);
  control("b-stop",stop);
  control("answer",function() {
    if (!validSelection() || !transmitOK() || inTx() || busy() || !ft8.open) return;
    const id = selected.row.id, next = ft8.next;
    sheet.close();
    request("ft8 reply "+id,"Reply",() => ft8.tx && ft8.next && ft8.next !== next,true);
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
                  pairing:"Connection",reply:"Reply to station",steps:"QSO sequence",match:"Run ATU"};
  function openSheet(name) {
    display = name;
    Object.keys(titles).forEach(id => show(id,id === name));
    write("heading",titles[name]);
    if (!sheet.open) sheet.showModal();
    sheet.scrollTop = 0;
    if (name === "choose") { drawBands(); loadPresets(); }
    if (name === "propagation") drawStats();
    if (name === "steps") showTx(ft8);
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
                                        settings:"options","b-tone":"options",sequence:"steps","rx-stats":"propagation",
                                        "display-btn":"display-settings"})) control(id,() => openSheet(name));
  control("reload",refreshWx);
  function options() {
    const live = ready(), open = live && !!ft8.open, tx = inTx(), changing = busy();
    const ask=missingAccess() && !tx && !changing, canTx=transmitOK();
    const frozen=(!allowed() && !ask) || !open || changing || tx;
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
    el("less").disabled = noDial || !cap || state.pwr <= 0.1;
    el("more").disabled = noDial || !cap || Math.round(state.pwr*10) >= cap;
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
    ["tx","cq","auto"].forEach(function(k) {
      const on = !!(open && ft8[k]), id = "b-"+k;
      pressed(id,on);
      el(id).disabled = frozen || (!on && !canTx && !ask);
    });
    write("b-tx",open && ft8.tx ? (phone.matches ? "Armed" : "TX armed") : "Arm TX");
    write("b-cq",open && ft8.cq ? "CQ on" : "Call CQ");
    const mode = ft8 ? PROTOS[ft8.proto] : "FT8";
    write("mode",mode); write("b-mode",mode); write("b-open",ft8 && ft8.open ? "Close" : "Open");
    write("v-txf",open ? ft8.txf : "—"); write("tone",open ? "TX " + ft8.txf + " Hz" : "");
    write("config",live && !open ? (otherApp() ? "Busy" : "Open") : live ? state.pwr.toFixed(1) + " W" : "Radio");
    const access = !live ? "Offline" : auth.role === "view" ? "Pair" : radio.can() ? "Take control" :
      !auth.tx ? "RX only" : auth.ctl.mine ? "In control" : "Ready";
    write("role",access); el("connection").title = access + " · Pairing and control";
    el("connection").dataset.ok = allowed() ? "1" : "0";
    el("connection").setAttribute("aria-label",access+". Connection and pairing");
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
    phonePrefs.set("lastPower",medianPower?"median":"peak");
    readings(m);
  });
  control("swr-mode",()=>{
    const m=meter.read(ticks());
    if (!ready() || !m.last || inTx() || !m.swrStats) return;
    medianSWR=!medianSWR;
    phonePrefs.set("lastSWR",medianSWR?"median":"peak");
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
    const transmitting = live && (m.tx || !!state.tx), sending = open && f.sending;
    const msg = open ? (f.next || "").replace(/^CQ_/,"CQ ") : "";
    const queue = !!(msg && f.tx), onAir = transmitting && sending;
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
    readings(live ? m : {fresh:false});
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
    write("stage",!live ? "Link unavailable" : transmitting ? onAir ? "Transmitting" : "Radio transmitting" :
      !open ? "Digital app" : sending ? "Awaiting TX data" : msg ? queue ? "Next transmission" : "Queued · TX off" :
      !f.tx ? (f.cq ? "TX off · CQ on" : f.qso ? "TX off · QSO" : "TX off") :
      f.cq ? "Armed · CQ" : f.hound ? "Armed · Hound" : f.qso ? "Armed · QSO" :
      f.auto ? "Armed · Auto" : "Armed · idle");
    write("next",!live ? "Check the radio for TX" : transmitting ? onAir ? lastTxMsg || msg || "FT8" : "Check radio" :
      !allowed() && !msg ? (auth.role === "view" ? "Pair to operate" : "Take control to operate") :
      !open ? (otherApp() ? "Close the other app on the radio first" : "Tap the mode, then Open") : f.nocall ? "Set callsign on the radio" : msg || (f.qso ? "Waiting for reply" : f.logged && f.logged_s >= 0 && f.logged_s < 90 ? "Logged · " + f.logged :
      f.auto ? (f.tx ? "Auto reply enabled" : "Listening · Auto on") : "Listening for calls"));
    el("led-wf").classList.toggle("off",!open || Date.now()-wf.last > 5000);
    options();
    if (sheet.open && display === "propagation") refreshUi();
    if (sheet.open && display === "choose" && bandSnapshot() !== drawBands.snapshot) drawBands();
    if (!lastStats || now-lastStats > 5000) drawStats();
  }

  function newFt8() {
    const f = ft8;
    ft8At = ticks();
    if (newFt8.proto !== f.proto || newFt8.open !== f.open) {
      newFt8.proto = f.proto; newFt8.open = f.open; resetDial();
      logDirty=true; drawLog();
    }
    if (!f.open) wf.closed("Open the digital app in Radio controls");
    if (f.next && !/^CQ[ _]/.test(f.next)) focus(f.next.split(" ")[0]);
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
    const changed = state && state.freq !== s.freq;
    state = s;
    if (changed) resetDial();
    meter.key(!!s.tx);
    if (s.tx && tuningAt) { tuningAt = 0; status("Radio reports TX"); }
    trip.tick(ticks()); acknowledge(true); render();
  }
  function disconnect() {
    abort(); online = false; auth = state = ft8 = cap = null; meter.reset();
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
  const charts = {"m-wf":["Waterfall","wave"],"m-map":["Map","globe"],"m-none":["List only","list"]};
  const hello = [];
  const streamCommand = on => on ? "ft8 wf 1" : "ft8 wf 0";
  let streaming = false;
  function syncChart() {
    const id = Object.keys(charts).find(k => el(k).classList.contains("show")) || "m-none";
    write("view-name",charts[id][0]);
    el("view-symbol").setAttribute("href","#ft-"+charts[id][1]);
    el("display-btn").setAttribute("aria-label",charts[id][0]+". Change display and text size");
    for (const b of document.querySelectorAll("#view-choices button[data-chart]")) b.setAttribute("aria-pressed",String(b.dataset.chart === id));
    el("wall").dataset.chart = id;
    const want = visiblePane("m-wf");
    if (online && radio && streaming !== want && radio.send(streamCommand(want))) {
      streaming = want;
      wf.reset("Waiting for audio from the radio");
    }
    if (want) overlay();
    if (visiblePane("m-map")) map.draw();
  }
  function displayPrefs() {
    el("console").classList.toggle("large",large);
    el("console").classList.toggle("tall-wf",tall);
    pressed("tall-wf",tall); write("tall-wf",tall?"On":"Off");
    pressed("text-size",large); write("text-size",large ? "On" : "Off");
    pressed("tap-tone",tapTone); write("tap-tone",tapTone ? "On" : "Off");
  }
  AppWall.tabs("ft8",function(id) { if (charts[id]) syncChart(); else syncFeed(); });
  bindRules();syncChart();displayPrefs();syncFeed();
  for (const b of document.querySelectorAll("#view-choices button[data-chart]")) b.onclick = function() {
    document.querySelector('[data-t="'+this.dataset.chart+'"]').click();
    sheet.close();
  };
  for (const b of document.querySelectorAll("[data-feed]")) b.onclick = function() {
    const f=this.dataset.feed;
    if(f==="all" && this.getAttribute("aria-pressed")==="true"){
      openSheet("report-filters");return;
    }
    if (f === "all") document.querySelector('.filters [data-filter="'+f+'"]').click();
    document.querySelector(f==="qso" ? '[data-t="m-rx"]' : '[data-t="m-dec"]').click();
    chooseLog(f==="finished");
  };
  control("tall-wf",()=>{tall=!tall;phonePrefs.set("tall",Number(tall));displayPrefs();});
  control("text-size",() => { large=!large; phonePrefs.set("large",Number(large)); displayPrefs(); });
  control("tap-tone",() => { tapTone=!tapTone; phonePrefs.set("tap",Number(tapTone)); displayPrefs(); });
  control("clear-phone",() => { el("b-clear").click(); sheet.close(); });
  phone.addEventListener("change",() => {
    if (!phone.matches) {
      chooseLog(false);
      resumeLists();
      if (sheet.open && ["display-settings","report-filters"].includes(display)) sheet.close();
    }
    recheckRows();syncChart();render();
  });
  // Make both generations of the configurator header collapse on small screens.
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
  function placeTools(){
    const nav=el("phone-nav"), bar=header.querySelector(".bar"), old=el("clock").parentNode;
    if(phone.matches){
      bar.insertBefore(el("conditions"),bar.querySelector(".brand"));
      if (filter!=="all") document.querySelector('.filters [data-filter="all"]').click();
      logDirty=true;
      el("b-tx").before(el("settings"));
      nav.prepend(el("display-btn")); nav.append(el("connection"));
    } else {
      el("strip").append(el("settings"));
      for (const id of ["conditions","display-btn","connection"]) old.insertBefore(el(id),el("clock"));
    }
  }
  placeTools(); phone.addEventListener("change",placeTools);
  radio = AppWall.connect({
    hello:hello,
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
      if (on) { abort(); meter.reset(); if (sheet.open) sheet.close(); }
      else syncChart();
      render();
    },
    onError:function(msg) {
      abort();
      if (/^(view only|controlled by|session revoked)/.test(msg) && sheet.open) sheet.close();
    },
    onAccess:function(role,tx,ctl) {
      const lostTX = auth && auth.tx && !tx;
      const lostControl = role === "view" || (!ctl.mine && (ctl.who !== "none" || auth?.ctl.mine));
      auth = {role,tx,ctl};
      if (lostControl) abort();
      if(lostTX){endHold();cancelEnable();}
      if ((lostControl || lostTX) && sheet.open && ["choose","reply","match"].includes(display)) sheet.close();
      render();
    },
    onText:function(head,body) {
      if (head === "ft8") { ft8 = JSON.parse(body); newFt8(); }
      else if (head === "state") { newState(JSON.parse(body)); }
      else if (head === "ft8r") addRow(JSON.parse(body));
      else if (head === "pwrmax") cap = /^\d+$/.test(body) && +body > 0 ? Math.min(+body,70) : null;
      else if (meter.frame(head,body,ticks())) {
        // panel_app_history runs after the two initial snapshots and before the next panel meter.
        // This boundary also holds on slow Wi-Fi. A timer would misclassify delayed history as live.
        if (state && ft8) replay = false;
        if (head === "m") rxFrames++;
        if (head === "t" && trip.busy()) trip.cancel("TX started. Band change cancelled.");
        if (head === "t" || !wasFresh || liveTx) render();
      }
    },
    onBinary:function(buf) { if (ft8 && ft8.open && streaming && visiblePane("m-wf")) wf.row(buf); }
  });

  function leave() {
    endHold();cancelEnable();
    trip.cancel("Band change cancelled while away");
    releaseTune();
    if (sheet.open && ["choose","reply","match","takeover"].includes(display)) sheet.close();
  }
  document.addEventListener("visibilitychange",function() {
    if (document.hidden) leave();
    else { checkLogDay(); meter.reset(); render(); loadPresets(); logDirty=true; }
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
    if (wasFresh && !ready()) { abort(); if (sheet.open && display !== "pairing") sheet.close(); }
    wasFresh = ready();
    if (phone.matches && !document.hidden) { checkLogDay(); if (wasFresh) refreshLog(); }
    if (wasFresh && nextCache === 0 && !cacheLoading) readCache();
    if (tuningAt && now - tuningAt > 5500) {
      tuningAt = 0; status("No tuner TX confirmed. Check the radio.",true);
    }
    trip.tick(now); acknowledge(); render();
  },200);
  setInterval(function() { if (online && !document.hidden) readCache(); },300000);
  if (typeof ResizeObserver !== "undefined") {
    const resize = new ResizeObserver(function() { overlay(); if (visiblePane("m-map")) map.draw(); });
    resize.observe(el("wfb"));
    resize.observe(el("map"));
  }
  render();
}
