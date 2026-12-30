"use strict";
const C=globalThis.TCWCollectorCore, $=id=>document.getElementById(id),fields=["root","row","author","body","idAttr"];
let tab=null,platform="",previewed=false,busy=false;
function spec(){return Object.fromEntries([["platform",platform],...fields.map(k=>[k,$(k).value.trim()])]);}
function statusText(s){$("result").textContent=s;}
function ready(){ $("start").disabled=!previewed||busy||!platform; $("preview").disabled=busy||!platform; }
function send(kind,extra={}){return chrome.runtime.sendMessage({kind,tabId:tab?.id,...extra});}
function serializeInput(){previewed=false;ready();$("samples").replaceChildren();}
async function refresh(){try{const r=await send("status");if(r.ok)$("conn").textContent=(r.connected?"Authenticated to local plugin":"Not authenticated to local plugin")+" | "+r.captureCount+" selected tab(s) | "+r.sent+" sent / "+r.accepted+" accepted / "+r.rejected+" rejected | "+r.queued+" queued"+(r.error?" | "+r.error:"");}catch{$("conn").textContent="Collector service unavailable."}}
(async()=>{
  [tab]=await chrome.tabs.query({active:true,currentWindow:true});platform=C.platformFor(tab?.url||"");
  $("platform").textContent=platform?("Detected platform: "+platform):"Unsupported or non-chat page. Open a supported live chat.";
  const d=platform?C.defaults[platform]:null;if(d&&!d.manual){for(const k of fields)$(k).value=d[k]||"";}
  for(const k of fields)$(k).addEventListener("input",serializeInput);
  ready();refresh();
})().catch(e=>statusText(e.message));
$("preview").onclick=async()=>{
  busy=true;previewed=false;ready();$("samples").replaceChildren();
  try{const r=await send("preview",{spec:spec()});if(!r?.ok)throw new Error(r?.error||"Preview failed.");
    statusText(r.matches+" valid message rows from "+r.rows+" candidate rows. Check the examples below; they must be public live chat.");
    for(const s of r.samples){const li=document.createElement("li");li.textContent=s.username+": "+s.message.slice(0,160);$("samples").append(li);}
    previewed=r.matches>0;if(!previewed)statusText("No matching public message yet. Correct selectors or wait for messages, then preview again.");
  }catch(e){statusText(e.message);}finally{busy=false;ready();}
};
$("start").onclick=async()=>{
  busy=true;ready();try{
    const result=await send("begin",{spec:spec(),token:$("token").value});
    if(!result?.ok)throw new Error(result?.error||"Start failed.");
    $("token").value="";previewed=false;statusText("Started. Skipped "+result.initialSkipped+" existing rows. Captures only new visible chat on this tab; wait for authentication.");
  }catch(e){statusText(e.message);}finally{busy=false;ready();refresh();}
};
$("stop").onclick=async()=>{const r=await send("end");statusText(r.ok?"Stopped selected tab.":r.error);serializeInput();refresh();};
$("stopAll").onclick=async()=>{const r=await send("endAll");statusText(r.ok?"All captures stopped and pairing token erased.":r.error);serializeInput();refresh();};
setInterval(refresh,1500);