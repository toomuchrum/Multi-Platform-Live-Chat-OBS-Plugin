/* Independent implementation. Public DOM selectors are functional compatibility data.
 * No browser-account access, HTML transport, external endpoints or SSN code.
 */
(function (root) {
  "use strict";
  const defaults = {
    nimo: {root:".nimo-room__chatroom",row:".nimo-room__chatroom__message-item",author:".nm-message-nickname",body:".content",idAttr:"data-message-id"},
    loco: {root:".chat-elements-list",row:"[data-chat-message-id]",author:".loco-chat-message-user-name",body:"",idAttr:"data-chat-message-id"},
    fc2: {root:"#js-commentListContainer",row:".js-commentLine",author:".js-commentUserName",body:".js-commentText",idAttr:"data-message-id"},
    soop: {root:"#chat_area, #chatbox",row:".chatting-list-item",author:".username [user_nick], .channel-text",body:".message-text, span[type^='body'][color='label/labelSecondary']",idAttr:"data-message-id"},
    vk: {root:"#react_rootVideoChat",row:"[class^='VideoChat-module__message--']",author:"[class^='VideoChat-module__ownerName--']",body:"[class^='VideoChat-module__messageText--']",idAttr:"data-message-id"},
    pilled: {root:"app-comment-tree-foxhole",row:"app-comment",author:".live-chat-username",body:"#ProofText",idAttr:"data-message-id"},
    jaco: {root:".chat-box",row:".item-box",author:".comment-nickname",body:".comment-desc-con",idAttr:"data-message-id"},
    bigo: {root:".chat__container",row:":scope > *",author:".user-name",body:".user-text-content",idAttr:"data-message-id"}
  };
  // Restrict host suffix matching to exact suffix boundaries. Exclude private messaging
  // and management pages by limiting the accepted page routes wherever known.
  const routes = [
    ["nimo",["www.nimo.tv","dashboard.nimo.tv"],/^\/popout\/chat\/[^/]+/i],
    ["loco",["loco.gg","loco.com"],/^\/(?:stream|streamers|chat\/streamers|dashboard)\//i],
    ["jaco",["jaco.live"],/^\/(?:golive|live|stream|watch|room)(?:\/|$)/i],
    ["fc2",["live.fc2.com"],/^\/(?:[0-9]+|[a-z]+\/[0-9]+)\/?$/i],
    ["soop",["www.sooplive.com"],/^\/chat\//i],
    ["soop",["play.sooplive.com","play.sooplive.co.kr"],/^\/[^/]+(?:\/|$)/],
    ["soop",["dashboard.sooplive.com"],/^\/popup\.php$/i],
    ["vk",["live.vkvideo.ru","vkplay.live","live.vkplay.ru"],/^\/[^/]+\/only-chat\/?$/i],
    ["vk",["vk.com"],/^\/(?:video|live)(?:-?\d)/i],
    ["vk",["vkvideo.ru"],/^\/live-?\d/i],
    ["rooter",["rooter.gg"],/^\/(?:studio|stream|watch|live|user|profile)(?:\/|$)/i],
    ["bigo",["bigo.tv"],/^\/(?:[a-z]{2}\/)?[^/]+(?:\/|$)/i],
    ["liveme",["liveme.com"],/^\/(?:[a-z]{2}\/)?(?:live|watch|stream|video|room)(?:\/|$)/i],
    ["pumpfun",["pump.fun"],/^\/(?:coin|livechat)\/[^/]+/i],
    ["substack",["substack.com"],/^\/(?:live-stream|live)(?:\/|$)/i],
    ["tiktok",["www.tiktok.com"],/^\/@[^/]+\/live\/?$/i],
    ["tiktok",["livecenter.tiktok.com"],/^\/(?:live|creator|dashboard)(?:\/|$)/i],
    ["dailymotion",["dailymotion.com"],/^\/(?:video|live)\/[^/]+/i],
    ["restream",["chat.restream.io"],/^\/(?:chat\/?)?$/i],
    ["pilled",["pilled.net"],/^\/(?:comment|foxhole)\/[^/]+/i],
    ["youtube",["www.youtube.com","youtube.com","studio.youtube.com"],/^\/live_chat(?:_replay)?\/?$/i],
    ["youtube",["www.youtube.com","youtube.com"],/^\/watch$/i],
    ["twitch",["twitch.tv"],/^\/(?:popout\/[^/]+\/chat|[^/]+\/chat)\/?$/i],
    ["kick",["kick.com"],/^\/(?:popout\/[^/]+\/chat|[^/]+\/chatroom)(?:\/|$)/i],
    ["rumble",["rumble.com"],/^\/(?:chat\/popup\/[^/]+|[^/]+\/live)(?:\/|$)/i],
    ["gettr",["gettr.com"],/^\/(?:liveHost|streaming|live|user)(?:\/|$)/i],
    ["odysee",["odysee.com"],/^\/\$\/popout(?:\/|$)/i],
    ["odysee",["odysee.com"],/^\/@[^/]+\/[^/]+/i],
    ["bitchute",["bitchute.com"],/^\/(?:popChat|video)\/[^/]+/i],
    ["instagram",["www.instagram.com"],/^\/(?:[^/]+\/live|accounts\/live)(?:\/|$)/i],
    ["facebook",["facebook.com"],/^\/(?:watch|live|[0-9]+\/videos)(?:\/|$)/i],
    ["dlive",["dlive.tv"],/^\/[^/]+\/?$/i],
    ["retake",["retake.tv"],/^\/(?:stream|watch|live)(?:\/|$)/i],
    ["x",["x.com","twitter.com"],/^\/(?:i\/broadcasts\/[^/]+|[^/]+\/(?:live|chat|livechat))\/?$/i],
    ["locals",["locals.com"],/^\/(?:post|upost|community|live)(?:\/|$)/i],
    ["gab",["gab.com"],/^\/(?:live\/[^/]+|[^/]+\/posts\/\d+)(?:\/|$)/i],
    ["niconico",["live.nicovideo.jp"],/^\/watch\/[^/]+/i]
  ];
  function suffix(host, value) { return host === value || host.endsWith("." + value); }
  function platformFor(url) {
    let u; try { u=new URL(url); } catch { return ""; }
    if(u.protocol !== "https:") return "";
    if(u.username || u.password) return "";
    if(/(?:^|\/)(?:messages|inbox|direct|private|whisper)(?:\/|$)/i.test(u.pathname)) return "";
    if(suffix(u.hostname,"substack.com") && u.searchParams.has("liveStream")) return "substack";
    if(u.hostname==="studio.youtube.com" && /(?:^|\/)live_chat(?:\/|$)/i.test(u.pathname)) return "youtube";
    for(const [platform,hosts,pattern] of routes) if(hosts.some(h=>suffix(u.hostname,h))&&pattern.test(u.pathname)) return platform;
    return "";
  }
  function safeSelector(s) {
    const value = typeof s==="string" ? s.trim() : "";
    if(!value||value.length>350||/^(?:\*|body|html|head|:root|:scope)$/i.test(value)) throw new Error("Use a narrow CSS selector, not the entire page.");
    return value;
  }
  function config(input,url) {
    const platform=platformFor(url);
    if(!platform || input.platform!==platform) throw new Error("Select a matching supported live chat page first.");
    const result={platform,root:safeSelector(input.root),row:safeSelector(input.row),author:safeSelector(input.author),body:safeSelector(input.body),idAttr:(input.idAttr||"").trim()};
    if(result.author===result.body||result.root===result.row||result.row===result.author||result.row===result.body) throw new Error("Container, row, author and body must be distinct.");
    if(result.idAttr&&!/^(?:id|data-[a-z0-9_-]{1,60})$/i.test(result.idAttr)) throw new Error("ID must be a row's id or data-* attribute.");
    return result;
  }
  const blocked = ".whispering, [data-private='true'], [data-is-private='true'], [aria-hidden='true'], [hidden], input, textarea, [contenteditable='true']";
  function visible(el) {
    if(!el||el.nodeType!==1||el.closest(blocked)||!el.getClientRects().length) return false;
    for(let parent=el; parent&&parent.nodeType===1; parent=parent.parentElement) {
      const s=parent.ownerDocument.defaultView.getComputedStyle(parent);
      if(s.display==="none"||s.visibility==="hidden"||s.visibility==="collapse"||s.opacity==="0") return false;
    }
    return true;
  }
  function normalize(s,limit) { return String(s??"").replace(/[\u0000-\u0008\u000B\u000C\u000E-\u001F\u007F]/g,"").trim().slice(0,limit); }
  function rowText(el, limit) { return normalize(el.innerText ?? "",limit); }
  function extractRow(row,spec) {
    if(!visible(row)||row.querySelector(".whispering, [data-private='true'], [data-is-private='true']")) return null;
    const authors=Array.from(row.querySelectorAll(spec.author)).filter(visible);
    const bodies=Array.from(row.querySelectorAll(spec.body)).filter(visible);
    if(authors.length!==1||bodies.length!==1||authors[0]===bodies[0]||authors[0].contains(bodies[0])||bodies[0].contains(authors[0])) return null;
    const username=rowText(authors[0],100),message=rowText(bodies[0],4000);
    if(!username||!message) return null;
    const nativeId=spec.idAttr ? normalize(row.getAttribute(spec.idAttr),200):"";
    return {username,message,nativeId};
  }
  function getRoot(doc,spec) {
    const roots=Array.from(doc.querySelectorAll(spec.root)).filter(visible);
    if(roots.length!==1) throw new Error("The container selector must match one visible chat container; found "+roots.length+".");
    if(roots[0]===doc.body||roots[0]===doc.documentElement) throw new Error("The whole document is not an allowed chat container.");
    return roots[0];
  }
  function scan(doc,spec) {
    const container=getRoot(doc,spec);
    const rows=Array.from(container.querySelectorAll(spec.row)).slice(-350);
    const result=[];
    for(const row of rows) {
      if(row===container) continue;
      const msg=extractRow(row,spec);
      if(msg) result.push({row,...msg});
    }
    return {container,records:result,totalRows:rows.length};
  }
  function hash(s) { let h=2166136261; for(let i=0;i<s.length;i++){h=Math.imul(h^s.charCodeAt(i),16777619);} return (h>>>0).toString(16).padStart(8,"0"); }
  class Seen {
    constructor(namespace, cap=4000) { this.namespace=namespace; this.cap=cap; this.native=new Map(); this.nodes=new WeakMap(); this.recent=new Map(); this.seq=0; }
    remember(item,at,emit) {
      const content=item.username+"\u001f"+item.message;
      const prior=this.nodes.get(item.row);
      if(prior&&prior.content===content&&prior.nativeId===item.nativeId) return null;
      this.nodes.set(item.row,{content,nativeId:item.nativeId});
      if(item.nativeId) {
        if(this.native.has(item.nativeId)) return null;
        this.native.set(item.nativeId,at);
        while(this.native.size>this.cap) this.native.delete(this.native.keys().next().value);
        return emit ? this.namespace+":native:"+item.nativeId : null;
      }
      // With no native ID, suppress immediate DOM re-renders only. Identical
      // messages beyond 2 seconds remain distinct; high-rate repeats may be suppressed.
      const key=hash(content), prev=this.recent.get(key);
      this.recent.set(key,at);
      while(this.recent.size>this.cap) this.recent.delete(this.recent.keys().next().value);
      if(!emit||(prev!==undefined&&at-prev<2000)) return null;
      return this.namespace+":row:"+at+":"+(++this.seq)+":"+key;
    }
  }
  const api={defaults,routes,platformFor,config,visible,extractRow,scan,hash,Seen};
  if(typeof module==="object"&&module.exports) module.exports=api;
  else root.TCWCollectorCore=api;
})(globalThis);