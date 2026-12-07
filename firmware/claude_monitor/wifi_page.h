#pragma once
// Página do ponto de acesso da placa (portal de configuração do Wi-Fi). Servida em http://192.168.4.1/.
// Lista as redes (GET /scan), envia a escolhida (POST /save) e acompanha o teste (GET /status).
static const char WIFI_PAGE[] = R"HTML(<!doctype html><html lang="pt-BR"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>Claude Monitor: Wi-Fi</title>
<style>
body{margin:0;background:#141413;color:#ece9e2;font:16px system-ui,-apple-system,Segoe UI,Roboto,sans-serif}
main{max-width:440px;margin:0 auto;padding:20px}
h1{font-size:22px;margin:4px 0 4px}p{color:#9a968d;margin:4px 0 16px}
.c{background:#1f1e1d;border:1px solid #2f2e2b;border-radius:12px;overflow:hidden;margin-bottom:14px}
.n{display:flex;justify-content:space-between;align-items:center;padding:13px 14px;border-top:1px solid #2f2e2b;cursor:pointer}
.n:first-child{border-top:0}.n.on{background:#6b3a27}.n small{color:#9a968d}
label{display:block;color:#9a968d;font-size:14px;margin:12px 0 6px}
input{box-sizing:border-box;width:100%;padding:13px;border-radius:10px;border:1px solid #2f2e2b;background:#2a2927;color:#ece9e2;font-size:16px}
button{width:100%;padding:14px;border:0;border-radius:10px;background:#d97757;color:#141413;font-size:17px;font-weight:600;margin-top:16px}
button.l{background:#2a2927;color:#ece9e2;font-weight:400;margin-top:0}
#st{padding:14px;border-radius:10px;margin-top:16px;display:none}
.ok{background:#173320;color:#5fd17a}.bad{background:#3b1714;color:#f59a8c}.wait{background:#2a2927}
.row{display:flex;gap:8px;align-items:center}.row input{flex:1}.row button{width:auto;margin:0;padding:13px}
</style></head><body><main>
<h1>Configurar o Wi-Fi</h1><p>Escolha a rede que a placa vai usar (só redes de 2,4 GHz).</p>
<div class="c" id="list"><div class="n"><small>Procurando redes...</small></div></div>
<button class="l" onclick="scan(1)">Procurar de novo</button>
<form onsubmit="return go()">
<label>Rede</label><input id="s" maxlength="32" autocomplete="off" autocapitalize="none" required>
<label>Senha</label><div class="row"><input id="p" type="password" maxlength="64" autocomplete="off">
<button type="button" class="l" onclick="var p=document.getElementById('p');p.type=p.type=='password'?'text':'password'">ver</button></div>
<button id="b">Conectar</button></form>
<div id="st"></div>
</main><script>
var $=function(i){return document.getElementById(i)},busy=0;
function bars(r){return r>-60?'••••':r>-70?'•••':r>-80?'••':'•'}
function scan(r){fetch('/scan'+(r?'?r=1':'')).then(function(x){return x.json()}).then(function(j){
 if(j.busy){setTimeout(scan,1500);if(!j.n||!j.n.length)return}
 var h='';(j.n||[]).forEach(function(n){h+='<div class="n" data-s="'+encodeURIComponent(n.s)+'"><span>'+
  n.s.replace(/[<>&"]/g,'')+'</span><small>'+(n.l?'🔒 ':'')+bars(n.r)+'</small></div>'});
 $('list').innerHTML=h||'<div class="n"><small>Nenhuma rede encontrada</small></div>';
 Array.prototype.forEach.call(document.querySelectorAll('.n[data-s]'),function(e){e.onclick=function(){
  Array.prototype.forEach.call(document.querySelectorAll('.n'),function(o){o.className='n'});e.className='n on';
  $('s').value=decodeURIComponent(e.getAttribute('data-s'));$('p').focus()}})}).catch(function(){setTimeout(scan,2000)})}
function show(c,t){var e=$('st');e.style.display='block';e.className=c;e.textContent=t}
function poll(){fetch('/status').then(function(x){return x.json()}).then(function(j){
 if(j.st=='testing'){show('wait','Testando "'+j.ssid+'"...');setTimeout(poll,1000)}
 else if(j.st=='done'){show('ok','Conectado! A placa está em '+j.ip+' ('+j.host+'). Pode voltar o celular para a sua rede.');busy=0}
 else if(j.st=='failed'){show('bad',j.msg);busy=0;$('b').disabled=false}
 else setTimeout(poll,1000)}).catch(function(){if(busy)show('wait','A placa trocou de canal para testar a rede. Se esta página parar, olhe a tela da placa.');setTimeout(poll,1500)})}
function go(){if(busy)return false;busy=1;$('b').disabled=true;show('wait','Enviando...');
 fetch('/save',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},
  body:'ssid='+encodeURIComponent($('s').value)+'&pass='+encodeURIComponent($('p').value)})
 .then(function(){setTimeout(poll,800)}).catch(function(){busy=0;$('b').disabled=false;show('bad','Não consegui falar com a placa.')});return false}
scan(0);
</script></body></html>)HTML";
