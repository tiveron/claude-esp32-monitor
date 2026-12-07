#pragma once
// Página de atualização pelo navegador: http://claude-monitor.local/update
// Envia o .bin com a senha (POST /update), mostra o progresso e espera a placa voltar (GET /update/info).
static const char OTA_PAGE[] = R"HTML(<!doctype html><html lang="pt-BR"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>Claude Monitor: atualizar</title>
<style>
body{margin:0;background:#141413;color:#ece9e2;font:16px system-ui,-apple-system,Segoe UI,Roboto,sans-serif}
main{max-width:460px;margin:0 auto;padding:20px}
h1{font-size:22px;margin:4px 0 4px}p{color:#9a968d;margin:4px 0 16px}
.c{background:#1f1e1d;border:1px solid #2f2e2b;border-radius:12px;padding:4px 14px;margin-bottom:14px}
.kv{display:flex;justify-content:space-between;padding:10px 0;border-top:1px solid #2f2e2b}.kv:first-child{border-top:0}
.kv span:first-child{color:#9a968d}
label{display:block;color:#9a968d;font-size:14px;margin:12px 0 6px}
input{box-sizing:border-box;width:100%;padding:13px;border-radius:10px;border:1px solid #2f2e2b;background:#2a2927;color:#ece9e2;font-size:16px}
input[type=file]{padding:10px}
button{width:100%;padding:14px;border:0;border-radius:10px;background:#d97757;color:#141413;font-size:17px;font-weight:600;margin-top:16px}
button:disabled{opacity:.5}
.bar{height:14px;background:#2f2e2b;border-radius:7px;overflow:hidden;margin-top:16px;display:none}
.bar div{height:100%;width:0;background:#d97757;transition:width .2s}
#st{padding:14px;border-radius:10px;margin-top:16px;display:none}
.ok{background:#173320;color:#5fd17a}.bad{background:#3b1714;color:#f59a8c}.wait{background:#2a2927}
small{color:#9a968d;display:block;margin-top:18px;line-height:1.45}
</style></head><body><main>
<h1>Atualizar o firmware</h1><p>Envie o arquivo .bin exportado pela Arduino IDE.</p>
<div class="c"><div class="kv"><span>Versão</span><span id="v">...</span></div>
<div class="kv"><span>Compilada em</span><span id="d">...</span></div>
<div class="kv"><span>Espaço para o firmware</span><span id="m">...</span></div></div>
<form onsubmit="return go()">
<label>Arquivo (claude_monitor.ino.bin)</label><input id="f" type="file" accept=".bin" required>
<label>Senha de atualização (aparece na tela da placa, em Configurações)</label>
<input id="p" type="password" autocomplete="current-password" required>
<button id="b">Atualizar</button></form>
<div class="bar" id="bar"><div id="fill"></div></div>
<div id="st"></div>
<small>Na IDE: Sketch &gt; Exportar binário compilado. Use o arquivo <b>claude_monitor.ino.bin</b>
da pasta build (não o .bootloader, .partitions nem o .merged). A tela mostra o progresso e a placa reinicia
sozinha. Se a versão nova não iniciar, a placa volta para a anterior.</small>
</main><script>
var $=function(i){return document.getElementById(i)},old='';
function st(c,t){var s=$('st');s.className=c;s.style.display='block';s.textContent=t}
function info(cb){var x=new XMLHttpRequest();x.open('GET','/update/info?'+Date.now());x.timeout=3000;
x.onload=function(){try{var j=JSON.parse(x.responseText);$('v').textContent=j.version;$('d').textContent=j.built;
$('m').textContent=Math.round(j.slot/1024)+' KB';cb&&cb(j)}catch(e){cb&&cb(null)}};
x.onerror=x.ontimeout=function(){cb&&cb(null)};x.send()}
function wait(n){setTimeout(function(){info(function(j){
if(j){st('ok','Pronto! A placa voltou com a versão '+j.version+' (compilada em '+j.built+').'+
(j.built==old?' A data é a mesma de antes: confira se exportou o binário novo.':''));$('b').disabled=false}
else if(n>40)st('bad','A placa não respondeu depois de reiniciar. Veja a tela dela: se a versão nova não iniciou, ela volta sozinha para a anterior.');
else wait(n+1)})},n?2000:4000)}
function go(){var f=$('f').files[0];if(!f)return false;
if(/bootloader|partitions|merged/i.test(f.name)){st('bad','Esse não é o arquivo certo: use o claude_monitor.ino.bin.');return false}
if(f.size<100000){st('bad','Arquivo pequeno demais para ser o firmware.');return false}
var d=new FormData();d.append('fw',f,f.name);var x=new XMLHttpRequest();x.open('POST','/update');
x.setRequestHeader('X-OTA-Password',$('p').value);x.setRequestHeader('X-OTA-Size',f.size);
$('b').disabled=true;$('bar').style.display='block';$('fill').style.width='0';st('wait','Enviando...');old=$('d').textContent;
x.upload.onprogress=function(e){if(e.lengthComputable){var p=Math.round(e.loaded*100/e.total);$('fill').style.width=p+'%';
st('wait','Gravando '+p+'%... não feche esta página.')}};
x.onload=function(){if(x.status==200){$('fill').style.width='100%';st('wait','Gravado. A placa está reiniciando...');wait(0)}
else{st('bad',x.responseText||('Erro '+x.status));$('b').disabled=false}};
x.onerror=function(){st('bad','A conexão caiu. Nada foi trocado: a versão atual continua. Tente de novo.');$('b').disabled=false};
x.send(d);return false}
info();
</script></body></html>)HTML";
