// First-party local display only. No remote image requests, markup injection or telemetry.
(() => {
  const container=document.getElementById("chat-container");
  const params=new URLSearchParams(location.hash.slice(1));
  const token=params.get("token")||"";
  let retry=1000,ws,timer;
  const limit=10;
  function append(m){
    if(typeof m.message!=="string"||typeof m.username!=="string"||typeof m.platform!=="string")return;
    const row=document.createElement("div");
    row.className="chat-message";
    const platform=document.createElement("span");platform.className="platform-badge";platform.textContent=m.platform.toUpperCase();
    const name=document.createElement("span");name.className="username";name.textContent=m.username+": ";
    const text=document.createElement("span");text.className="message-text";text.textContent=m.message;
    row.append(platform,document.createTextNode(" "),name,text);container.append(row);
    while(container.children.length>limit)container.firstElementChild.remove();
    setTimeout(()=>row.remove(),30000);
  }
  function connect(){
    if(!token||!/^[0-9a-f]{64}$/i.test(token)||!container)return;
    ws=new WebSocket("ws://127.0.0.1:8765");
    ws.onopen=()=>ws.send(JSON.stringify({type:"authenticate",token}));
    ws.onmessage=e=>{
      let m;try{m=JSON.parse(e.data)}catch{return;}
      if(m.type==="authenticated"){retry=1000;return;}
      if(m.type==="history"){container.replaceChildren();(m.messages||[]).slice(-limit).forEach(append);}
      if(m.type==="message")append(m);
      if(m.type==="clear")container.replaceChildren();
    };
    ws.onclose=e=>{clearTimeout(timer);if(e.code!==1008){timer=setTimeout(connect,retry);retry=Math.min(retry*2,15000);}};
    ws.onerror=()=>ws.close();
  }
  connect();
})();
