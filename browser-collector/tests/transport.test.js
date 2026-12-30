"use strict";
const assert=require("node:assert/strict"),vm=require("node:vm"),fs=require("node:fs"),path=require("node:path");
const C=require("../core.js"),script=fs.readFileSync(path.join(__dirname,"../background.js"),"utf8");
const url="https://pilled.net/comment/123",token="a".repeat(64);
let listener,removed,updated,state={},sockets=[];
const id="unit-extension",extensionUrl="chrome-extension://unit-extension/popup.html";
const tab={id:7,active:true,url};
const messages=[];
const chrome={runtime:{id,getURL:()=>extensionUrl,onMessage:{addListener:fn=>listener=fn}},storage:{session:{get:async k=>structuredClone({[k]:state[k]}),set:async x=>{Object.assign(state,structuredClone(x));}}},scripting:{executeScript:async()=>{}},tabs:{get:async()=>tab,sendMessage:async(tabId,r)=>{messages.push(r);if(r.kind==="preview")return {ok:true,url,platform:"pilled",rows:1,matches:1,samples:[{username:"Test",message:"Hello"}]};if(r.kind==="begin")return {ok:true,initialSkipped:1};return {ok:true};},onRemoved:{addListener:fn=>removed=fn},onUpdated:{addListener:fn=>updated=fn}}};
class FakeSocket {
  static OPEN=1;
  constructor(endpoint){this.endpoint=endpoint;this.readyState=0;this.bufferedAmount=0;this.sent=[];sockets.push(this);}
  open(){this.readyState=1;this.onopen?.();}
  send(value){this.sent.push(JSON.parse(value));}
  receive(value){this.onmessage?.({data:JSON.stringify(value)});}
  close(){this.readyState=3;this.onclose?.();}
}
const sandbox={chrome,TCWCollectorCore:C,WebSocket:FakeSocket,URL,crypto:{randomUUID:()=>"capture-test-1"},importScripts:()=>{},setTimeout:()=>123,clearTimeout:()=>{},Date};sandbox.globalThis=sandbox;
vm.createContext(sandbox);vm.runInContext(script,sandbox);
const popup={id,url:extensionUrl};const page={id,tab:{id:7},url,frameId:0};
const spec={platform:"pilled",root:"#chat",row:".row",author:".name",body:".msg",idAttr:"data-id"};
function request(r,sender=popup){return new Promise(resolve=>listener(r,sender,resolve));}
(async()=>{
  assert.equal((await request({kind:"begin",tabId:7,spec,token})).ok,false); // preview required
  assert.equal((await request({kind:"preview",tabId:7,spec})).ok,true);
  assert.equal((await request({kind:"begin",tabId:7,spec,token:"wrong"})).ok,false);
  assert.equal((await request({kind:"begin",tabId:7,spec,token})).ok,true);
  assert.equal(sockets.length,1);const ws=sockets[0];assert.equal(ws.endpoint,"ws://127.0.0.1:8765");ws.open();
  assert.deepEqual(ws.sent,[{type:"authenticate",token}]);
  const record={type:"ingest",platform:"pilled",id:"native:1",username:"??",message:"literal <img src=x> ??",timestamp:Date.now()};
  assert.equal((await request({kind:"collectorBatch",captureId:"capture-test-1",rows:[record]},page)).ok,true);
  assert.equal(ws.sent.length,1); // nothing transmitted before authenticated
  ws.receive({type:"authenticated",version:"2.0.0-dev"});assert.deepEqual(ws.sent[1],record);
  ws.receive({type:"ack",id:record.id,accepted:true});
  assert.equal((await request({kind:"status",tabId:7})).accepted,1);
  const other={...record,platform:"twitch",id:"wrong-host"};
  await request({kind:"collectorBatch",captureId:"capture-test-1",rows:[other]},page);
  assert.equal(ws.sent.length,2);
  assert.equal((await request({kind:"collectorBatch",captureId:"capture-test-1",rows:[record]},{...page,frameId:1})).ok,false);
  assert.equal((await request({kind:"collectorBatch",captureId:"capture-test-1",rows:[record]},{...page,url:"https://pilled.net/comment/666"})).ok,false);
  assert.equal((await request({kind:"endAll"})).ok,true);
  assert.equal(ws.readyState,3);assert.equal(state.tcwCaptures.token,"");assert.equal(Object.keys(state.tcwCaptures.captures).length,0);
  assert.equal((await request({kind:"collectorBatch",captureId:"capture-test-1",rows:[record]},page)).ok,false);
  assert.equal(ws.sent.length,2);
  console.log("PASS: popup and tab authorization, explicit preview, exact local endpoint, 64-hex token, auth-before-ingest, ack, cross-platform/iframe/path rejection, stop erases token and prevents capture.");
})().catch(e=>{console.error(e);process.exitCode=1;});
