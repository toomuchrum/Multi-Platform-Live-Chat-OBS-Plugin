"use strict";
const assert=require("node:assert/strict"),C=require("../core.js");
assert.equal(C.platformFor("https://www.nimo.tv/popout/chat/1000"),"nimo");
assert.equal(C.platformFor("https://www.nimo.tv.evil.test/popout/chat/1000"),"");
assert.equal(C.platformFor("https://x.com/i/chat/123"),"");
assert.equal(C.platformFor("http://pilled.net/comment/123"),"");
assert.equal(C.platformFor("https://pilled.net/comment/123"),"pilled");
assert.equal(C.platformFor("https://dashboard.sooplive.com/popup.php?streamerId=example"),"soop");
assert.equal(C.platformFor("https://live.vkvideo.ru/example/only-chat"),"vk");
assert.equal(C.platformFor("https://chat.restream.io/chat"),"restream");
assert.equal(C.platformFor("https://www.tiktok.com/@example/live"),"tiktok");
const spec=C.config({platform:"pilled",root:"#chat",row:".row",author:".name",body:".body",idAttr:"data-id"},"https://pilled.net/comment/123");
assert.throws(()=>C.config({...spec,body:".name"},"https://pilled.net/comment/123"));
assert.throws(()=>C.config({...spec,root:"body"},"https://pilled.net/comment/123"));
assert.throws(()=>C.config({...spec,idAttr:"onclick"},"https://pilled.net/comment/123"));
assert.throws(()=>C.config({...spec,platform:"twitch"},"https://pilled.net/comment/123"));
const doc={defaultView:{getComputedStyle(el){return {display:el.hide?"none":"block",visibility:"visible",opacity:"1"};}}};
function el(text="",id="",hide=false){
  return {nodeType:1,innerText:text,hide,ownerDocument:doc,parentElement:null,closest(){return null;},getClientRects(){return this.hide?[]:[{}];},contains(other){return other===this;},querySelector(){return null;},querySelectorAll(){return [];},getAttribute(){return id;}};
}
function row(name,msg,id="",hide=false){
  const r=el("",id,hide),a=el(name),b=el(msg);a.parentElement=r;b.parentElement=r;r.querySelectorAll=s=>s===".name"?[a]:s===".body"?[b]:[];return r;
}
const r1=row("??","<img src=x onerror=evil()> ��?? ??","m1"),r2=row("hidden","secret","h",true),r3=row("A","Testing","m2");
const container=el();container.querySelectorAll=()=>[r1,r2,r3];
doc.body=el();doc.documentElement=el();doc.querySelectorAll=s=>s==="#chat"?[container]:[];
const parsed=C.scan(doc,spec);
assert.equal(parsed.records.length,2);
assert.equal(parsed.records[0].message,"<img src=x onerror=evil()> ��?? ??"); // keep literal text, renderer escapes
const seen=new C.Seen("room");
assert.equal(seen.remember(parsed.records[0],1000,false),null); // skip startup history
assert.equal(seen.remember({...parsed.records[0],row:row("A","B","m1")},1001,true),null); // native-id duplicate
assert.equal(seen.remember(parsed.records[1],1001,true),"room:native:m2");
assert.equal(seen.remember(parsed.records[1],1002,true),null); // same node
const noId={row:row("X","Same"),username:"X",message:"Same",nativeId:""};
assert.ok(seen.remember(noId,2000,true));
assert.equal(seen.remember({...noId,row:row("X","Same")},2500,true),null); // immediate rerender
assert.ok(seen.remember({...noId,row:row("X","Same")},5001,true)); // legitimate later repeat
assert.equal(C.extractRow(r2,spec),null);
const privateRow=row("Private","secret");privateRow.querySelector=()=>({});assert.equal(C.extractRow(privateRow,spec),null);
doc.querySelectorAll=()=>[container,el()];assert.throws(()=>C.scan(doc,spec),/one visible/);
console.log("PASS: platform/host allowlist, selector validation, synthetic DOM visibility/extraction, Unicode/literal text, startup suppression, stable ID dedup, fallback replay suppression, private row exclusion.");
