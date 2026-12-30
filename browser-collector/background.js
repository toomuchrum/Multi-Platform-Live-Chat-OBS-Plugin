"use strict";
importScripts("core.js");
const core=globalThis.TCWCollectorCore, endpoint="ws://127.0.0.1:8765";
const SESSION_KEY="tcwCaptures";
let ws=null,token="",auth=false,connecting=false,retryTimer=null,queue=[],sent=0,accepted=0,rejected=0,pending=new Map(),lastError="",generation=0;
let operations=Promise.resolve();
function serial(fn){const run=operations.then(fn);operations=run.catch(()=>{});return run;}
const previews=new Map();
async function state(){
  const stored=await chrome.storage.session.get(SESSION_KEY);
  return stored[SESSION_KEY]||{token:"",captures:{}};
}
async function save(s){await chrome.storage.session.set({[SESSION_KEY]:s});}
function validToken(s){return typeof s==="string"&&/^[0-9a-f]{64}$/i.test(s);}
function disconnect(){
  generation++; if(retryTimer)clearTimeout(retryTimer);retryTimer=null;
  const old=ws;ws=null;auth=false;connecting=false;pending.clear();
  if(old){try{old.close();}catch{}}
}
function flush(){
  if(!auth||!ws||ws.readyState!==WebSocket.OPEN)return;
  while(queue.length&&ws.bufferedAmount<262144){
    const entry=queue.shift();
    ws.send(JSON.stringify(entry.event)); pending.set(entry.event.id,Date.now()); sent++;
    for(const [id,time] of pending){if(Date.now()-time>15000)pending.delete(id);}
    while(pending.size>400)pending.delete(pending.keys().next().value);
  }
  if(queue.length)setTimeout(flush,250);
}
function connect(nextToken){
  if(nextToken!==token){disconnect();queue=[];token=nextToken;}
  if(!validToken(token)||auth||connecting)return;
  lastError="";connecting=true;const current=++generation;
  try{ws=new WebSocket(endpoint);}catch{connecting=false;lastError="Local plugin endpoint unavailable.";return;}
  const currentWs=ws;
  let timeout=setTimeout(()=>{if(generation===current&&!auth){lastError="Authentication timed out.";currentWs.close();}},5000);
  currentWs.onopen=()=>{if(current===generation)currentWs.send(JSON.stringify({type:"authenticate",token}));};
  currentWs.onmessage=ev=>{
    if(current!==generation||typeof ev.data!=="string"||ev.data.length>16384)return;
    let data;try{data=JSON.parse(ev.data);}catch{return;}
    if(!auth&&data.type==="authenticated"){
      auth=true;connecting=false;lastError="";clearTimeout(timeout);flush();
    }else if(auth&&data.type==="ack"&&typeof data.id==="string"&&pending.has(data.id)){
      pending.delete(data.id);if(data.accepted===true)accepted++;else rejected++;
    }else if(data.type==="error"){
      lastError=auth?"Local plugin rejected a message.":"Local plugin rejected authentication.";
      if(!auth){queue=[];clearTimeout(timeout);currentWs.close();}
    }
    // Never execute commands sent by the server. Acknowledgments are informational.
  };
  currentWs.onerror=()=>{if(current===generation)lastError="Local OBS chat plugin is not reachable.";};
  currentWs.onclose=()=>{
    clearTimeout(timeout);if(current!==generation)return;
    auth=false;connecting=false;ws=null;pending.clear();
    if(queue.length&&!retryTimer)retryTimer=setTimeout(()=>{retryTimer=null;connect(token);},2000);
  };
}
function validEvent(e,platform) {
  return e&&e.type==="ingest"&&e.platform===platform&&typeof e.id==="string"&&e.id.length>0&&e.id.length<=256&&
    typeof e.username==="string"&&e.username.length>0&&e.username.length<=100&&
    typeof e.message==="string"&&e.message.length>0&&e.message.length<=4000&&
    Number.isFinite(e.timestamp)&&Math.abs(Date.now()-e.timestamp)<300000;
}
async function inject(tabId) {
  // activeTab means only the user-selected tab. No browser-wide host permissions.
  await chrome.scripting.executeScript({target:{tabId},files:["core.js","collector.js"]});
}
async function getTab(tabId) {
  if(!Number.isInteger(tabId)) throw new Error("No selected tab.");
  let tab=await chrome.tabs.get(tabId);
  if(!tab?.active||!tab.url)throw new Error("Return to the selected live chat tab.");
  return tab;
}
function popupSender(sender) {return !sender.tab&&sender.id===chrome.runtime.id&&sender.url===chrome.runtime.getURL("popup.html");}
chrome.runtime.onMessage.addListener((r,sender,respond)=>{
  serial(async()=>{
    if(!r||sender.id!==chrome.runtime.id)throw new Error("Invalid request.");
    if(r.kind==="collectorBatch"||r.kind==="collectorStopped"){
      const tabId=sender.tab?.id;if(!Number.isInteger(tabId)||sender.frameId!==0)return {ok:false};
      const st=await state(),c=st.captures[String(tabId)];
      if(!c||c.id!==r.captureId||c.url!==sender.url||core.platformFor(sender.url)!==c.platform)return {ok:false};
      if(r.kind==="collectorStopped"){
        queue=queue.filter(entry=>entry.captureId!==c.id);
        delete st.captures[String(tabId)]; if(!Object.keys(st.captures).length){st.token="";disconnect();queue=[];token="";}
        await save(st);return {ok:true};
      }
      if(!Array.isArray(r.rows)||r.rows.length>40)return {ok:false};
      if(st.token!==token)connect(st.token);
      for(const e of r.rows){if(validEvent(e,c.platform)&&queue.length<200)queue.push({captureId:c.id,event:e});}
      connect(st.token);flush();return {ok:true};
    }
    if(!popupSender(sender)) throw new Error("Use the collector popup.");
    const st=await state();
    if(r.kind==="status"){
      return {ok:true,active:!!st.captures[String(r.tabId)],captureCount:Object.keys(st.captures).length,
              connected:auth,sent,accepted,rejected,queued:queue.length,error:lastError};
    }
    if(r.kind==="endAll"){
      for(const tabId of Object.keys(st.captures)) await chrome.tabs.sendMessage(+tabId,{kind:"end"}).catch(()=>{});
      await save({token:"",captures:{}});previews.clear();disconnect();queue=[];token="";return {ok:true};
    }
    const tab=await getTab(r.tabId),key=String(tab.id);
    if(r.kind==="end"){
      queue=queue.filter(entry=>entry.captureId!==st.captures[key]?.id);
      delete st.captures[key]; await chrome.tabs.sendMessage(tab.id,{kind:"end"}).catch(()=>{});
      if(!Object.keys(st.captures).length){st.token="";disconnect();queue=[];token="";}
      await save(st);previews.delete(tab.id);return {ok:true};
    }
    if(r.kind==="preview"){
      const spec=core.config(r.spec,tab.url);await inject(tab.id);
      const result=await chrome.tabs.sendMessage(tab.id,{kind:"preview",spec});
      if(result?.ok&&result.matches>0&&result.url===tab.url)previews.set(tab.id,{url:tab.url,spec,until:Date.now()+300000});
      else previews.delete(tab.id);
      return result||{ok:false,error:"Could not preview."};
    }
    if(r.kind==="begin"){
      const spec=core.config(r.spec,tab.url),p=previews.get(tab.id);
      if(!p||p.until<Date.now()||p.url!==tab.url||JSON.stringify(p.spec)!==JSON.stringify(spec))throw new Error("Preview the same selectors first.");
      const selected=r.token||st.token;if(!validToken(selected))throw new Error("Enter the local plugin pairing token.");
      if(st.token&&selected!==st.token&&Object.keys(st.captures).some(x=>x!==key)) throw new Error("Stop all captures before changing the pairing token.");
      await inject(tab.id); const id=crypto.randomUUID();
      const result=await chrome.tabs.sendMessage(tab.id,{kind:"begin",spec,url:tab.url,captureId:id});
      if(!result?.ok)return result||{ok:false,error:"Capture could not start."};
      st.token=selected;st.captures[key]={id,url:tab.url,platform:spec.platform};await save(st);
      connect(selected);return {ok:true,initialSkipped:result.initialSkipped};
    }
    throw new Error("Unknown request.");
  }).then(respond,e=>respond({ok:false,error:e.message==="Could not establish connection. Receiving end does not exist."?"Open a supported chat page again.":String(e.message||"Collector error").slice(0,180)}));
  return true;
});
chrome.tabs.onRemoved.addListener(id=>serial(async()=>{
  const st=await state();if(st.captures[String(id)]){queue=queue.filter(entry=>entry.captureId!==st.captures[String(id)].id);delete st.captures[String(id)];if(!Object.keys(st.captures).length){st.token="";disconnect();queue=[];token="";}await save(st);}previews.delete(id);
}));
chrome.tabs.onUpdated.addListener((id,change)=>serial(async()=>{
  if(!change.url&&change.status!=="loading")return;
  const st=await state();const c=st.captures[String(id)];if(c&&(change.status==="loading"||change.url!==c.url)){
    queue=queue.filter(entry=>entry.captureId!==c.id);delete st.captures[String(id)];await chrome.tabs.sendMessage(id,{kind:"end"}).catch(()=>{});
    if(!Object.keys(st.captures).length){st.token="";disconnect();queue=[];token="";}await save(st);
  }previews.delete(id);
}));