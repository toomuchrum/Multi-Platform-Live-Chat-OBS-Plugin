/* Runs only after the user has explicitly clicked Preview/Start in the extension. */
(() => {
  "use strict";
  if(globalThis.__TCWCollectorInstalled) return;
  globalThis.__TCWCollectorInstalled=true;
  const core=globalThis.TCWCollectorCore;
  let active=null,timer=null,observer=null;
  function stop(reason) {
    if(observer) observer.disconnect(); observer=null;
    if(timer) clearTimeout(timer); timer=null;
    const capture=active; active=null;
    if(capture&&reason) chrome.runtime.sendMessage({kind:"collectorStopped",captureId:capture.id,reason}).catch(()=>{});
  }
  function tick() {
    timer=null; if(!active) return;
    if(location.href!==active.url){stop("Page changed. Use Preview and Start again.");return;}
    try {
      const parsed=core.scan(document,active.spec),out=[],now=Date.now();
      for(const item of parsed.records) {
        const id=active.seen.remember(item,now,true);
        if(id) out.push({type:"ingest",platform:active.spec.platform,id,username:item.username,message:item.message,timestamp:now});
      }
      active.misses=0;
      for(let i=0;i<out.length;i+=40) chrome.runtime.sendMessage({kind:"collectorBatch",captureId:active.id,rows:out.slice(i,i+40)}).catch(()=>{});
    } catch {
      if(++active.misses>8){stop("Chat container disappeared or no longer matched.");return;}
    }
  }
  function schedule(){if(!timer)timer=setTimeout(tick,250);}
  chrome.runtime.onMessage.addListener((request,_sender,respond)=>{
    if(!request||!["preview","begin","end"].includes(request.kind)) return;
    try {
      if(request.kind==="end"){stop();respond({ok:true});return;}
      const spec=core.config(request.spec,location.href), parsed=core.scan(document,spec);
      if(request.kind==="preview"){
        respond({ok:true,url:location.href,platform:spec.platform,rows:parsed.totalRows,matches:parsed.records.length,
          samples:parsed.records.slice(-3).map(({username,message})=>({username,message}))});
        return;
      }
      if(request.url!==location.href) throw new Error("Page changed since preview.");
      if(parsed.records.length<1) throw new Error("Start requires a visible matching example. Wait for live public chat.");
      stop();
      const seen=new core.Seen(core.hash(location.href),4000);
      for(const item of parsed.records) seen.remember(item,Date.now(),false);
      active={id:request.captureId,url:location.href,spec,seen,misses:0};
      observer=new MutationObserver(schedule);
      observer.observe(document.body,{childList:true,subtree:true,characterData:true,attributes:true,attributeFilter:["class","style","hidden","aria-hidden","data-message-id","id"]});
      // Initial backlog is not sent; only new matching rows after Start.
      respond({ok:true,initialSkipped:parsed.records.length});
    }catch(e){respond({ok:false,error:e.message});}
  });
  addEventListener("pagehide",()=>stop("Page closed or navigated."),{once:true});
})();