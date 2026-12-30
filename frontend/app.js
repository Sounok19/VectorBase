'use strict';
const $=id=>document.getElementById(id);
const paths={
 plus:'M12 5v14M5 12h14',close:'M6 6l12 12M18 6 6 18',
 chat:'M21 11.5a9 9 0 0 1-13.4 7.9L3 21l1.4-4.8A9 9 0 1 1 21 11.5Z',
 library:'M4 4v16M8 4v16M12 5v15M16 4l5 15',
 chart:'M4 20V11M10 20V4M16 20v-7M22 20V8',
 sliders:'M3 7h4m5 0h9M3 17h10m5 0h3M12 7a2.5 2.5 0 1 1-5 0 2.5 2.5 0 0 1 5 0ZM18 17a2.5 2.5 0 1 1-5 0 2.5 2.5 0 0 1 5 0Z',
 refresh:'M20 10a8 8 0 1 0-2 8M20 4v6h-6',
 panel:'M4 4h16q1 0 1 2v12q0 2-2 2H5q-2 0-2-2V6q0-2 1-2ZM9 4v16',
 upload:'M12 16V3m-5 5 5-5 5 5M4 15v4q0 2 2 2h12q2 0 2-2v-4',
 clip:'M20 11 11 20a5.5 5.5 0 1 1-8-8L13 2a4 4 0 0 1 6 6L9 18a2 2 0 1 1-3-3l9-9',
 layers:'m2 7 10-5 10 5-10 5L2 7Zm0 5 10 5 10-5M2 17l10 5 10-5',
 down:'m6 9 6 6 6-6',up:'M12 20V4m-7 7 7-7 7 7',go:'M6 18 18 6M7 6h11v11',
 cpu:'M5 5h14v14H5ZM9 9h6v6H9ZM9 2v3m6-3v3M9 19v3m6-3v3M2 9h3m-3 6h3m14-6h3m-3 6h3',
 shield:'m12 2 8 3v6q0 7-8 11-8-4-8-11V5l8-3Zm-4 9 3 3 5-5',
 file:'M5 2h9l5 5v15H5ZM14 2v6h5M8 12h8M8 16h6',
 pdf:'M5 2h9l5 5v15H5ZM14 2v6h5M7 18q5-4 5-8 0 6 5 7-5-2-10 1Z',
 book:'M12 6Q8 3 2 5v14q6-2 10 1 4-3 10-1V5q-6-2-10 1Zm0 0v14',
 bulb:'M9 17h6c0-3 4-4 4-8a7 7 0 0 0-14 0c0 4 4 5 4 8Zm1 4h4',
 time:'M21 12a9 9 0 1 1-18 0 9 9 0 0 1 18 0Zm-9-5v5l3 2',
 search:'M17 10a7 7 0 1 1-14 0 7 7 0 0 1 14 0ZM15 15l6 6',
 right:'m9 6 6 6-6 6',trash:'M3 6h18M6 6l1 15h10l1-15M9 6V3h6v3M10 10v7m4-7v7'
};
function icon(name){return '<svg aria-hidden="true" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"><path d="'+paths[name]+'"/></svg>'}
document.querySelectorAll('[data-icon]').forEach(n=>n.insertAdjacentHTML('afterbegin',icon(n.dataset.icon)));
const esc=s=>String(s).replaceAll('&','&amp;').replaceAll('<','&lt;').replaceAll('>','&gt;').replaceAll('"','&quot;').replaceAll("'","&#39;");
const cap=s=>s[0].toUpperCase()+s.slice(1);
const size=(n,label)=>n+' '+label+(n===1?'':'s');
const mobile=matchMedia('(max-width:900px)');
let docs=[],loaded=false,health,turns=[],chats=[],busy=false,settings={k:3,prompt:'original',task:'ask'},notice,bench;
let view='chat';
const modal=$('modal');
function toast(msg){
 $('toast').textContent=msg;$('toast').hidden=false;clearTimeout(notice);
 notice=setTimeout(()=>$('toast').hidden=true,4200);
}
async function api(path,options={}){
 let res;
 try{res=await fetch(path,options)}catch{throw Error('Connection failed. Check the FastAPI server and try again.')}
 if(res.status===204)return;
 const data=await res.json().catch(()=>({}));
 if(!res.ok)throw Error(Array.isArray(data.detail)?data.detail[0].msg:data.detail||'Request failed ('+res.status+')');
 return data;
}
function dialog(title,html,wide=false){
 modal.classList.toggle('wide',wide);
 modal.innerHTML='<div class="row"><h2 id="dialogTitle">'+esc(title)+'</h2><button id="dismiss" aria-label="Close">'+icon('close')+'</button></div>'+html;
 $('dismiss').onclick=()=>modal.close();
 if(!modal.open)modal.showModal();
 modal.scrollTop=0;
}
function closeMenu(){document.body.classList.remove('open')}
$('menu').onclick=()=>document.body.classList.toggle(mobile.matches?'open':'compact');
$('shade').onclick=$('closeMenu').onclick=closeMenu;
mobile.onchange=()=>document.body.classList.remove('open','compact');
document.addEventListener('keydown',e=>{if(e.key==='Escape')closeMenu()});
function route(){
 closeMenu();
 view=['library','benchmarks'].includes(location.hash.slice(1))?location.hash.slice(1):'chat';
 for(const id of ['chat','library','benchmarks'])$(id).hidden=id!==view;
 document.title='VectorBase · '+cap(view);
 $('pageTitle').textContent=cap(view);
 document.querySelectorAll('nav a').forEach(a=>{
  const active=a.hash==='#'+view;
  a.classList.toggle('active',active);
  if(active)a.setAttribute('aria-current','page');else a.removeAttribute('aria-current');
 });
 if(view==='benchmarks')renderBench();
 if(view==='library')refresh();
 window.scrollTo(0,view==='chat'&&turns.length?document.body.scrollHeight:0);
}
window.onhashchange=route;
document.querySelector('nav').onclick=closeMenu;
async function check(){
 try{health=await api('/health')}catch{health=null}
 $('health').classList.toggle('ready',health?.status==='ready');
 $('connection').textContent=!health?'API offline':!health.ollama?'Ollama offline':health.status==='ready'?'Ollama connected':'Check local setup';
 for(const option of $('model').options)option.disabled=Boolean(health&&!health.available_models.includes(option.value));
}
$('health').onclick=async()=>{
 await check();
 dialog('Local service',health?'<p>Ollama · '+(health.ollama?'Connected':'Offline')+'</p><p>C++ workers · '+(health.workers_ready?'Ready':'Build required')+'</p><h3>Available models</h3>'+health.available_models.map(m=>'<p>'+esc(m)+'</p>').join('')+'<p class="sub">If Ollama is offline, run serve-local.ps1 and check again.</p>':'Start the API with serve-api.ps1.');
};
function sync(){
 $('modeText').textContent=cap($('mode').value);
 $('modelText').textContent=$('model').selectedOptions[0].text;
 $('modelPick').hidden=settings.task==='search';
 $('send').innerHTML=icon(settings.task==='ask'?'up':'search');
 $('send').setAttribute('aria-label',settings.task==='ask'?'Send question':'Search passages');
 $('question').placeholder=settings.task==='ask'?'Ask a question about your documents…':'Search your documents for passages…';
 $('tune').title='Query settings · Top '+settings.k+' · '+settings.prompt;
}
$('mode').onchange=$('model').onchange=sync;
function showSettings(){
 closeMenu();
 dialog('Query settings','<p class="muted">Applies to your next request. Each question is answered independently.</p>'+
 '<form id="preferences"><label>Response<select id="task"><option value="ask">Answer with citations</option><option value="search">Search passages only</option></select></label>'+
 '<label>Retrieval<select id="retrieval"><option value="hybrid">Hybrid · HNSW + BM25</option><option value="semantic">Semantic · HNSW</option></select></label>'+
 '<label>Passages to retrieve (Top K)<select id="depth">'+[1,2,3,4,5].map(i=>'<option>'+i+'</option>').join('')+'</select></label>'+
 '<label>Prompt<select id="prompt"><option value="original">Original · up to two facts</option><option value="focused">Focused · single fact</option></select></label>'+
 '<div class="actions"><button class="primary">Apply settings</button></div></form>');
 $('depth').value=settings.k;$('task').value=settings.task;$('prompt').value=settings.prompt;$('retrieval').value=$('mode').value;
 $('task').onchange=()=>$('prompt').disabled=$('task').value==='search';$('task').onchange();
 $('preferences').onsubmit=e=>{
  e.preventDefault();settings={k:Number($('depth').value),task:$('task').value,prompt:$('prompt').value};
  $('mode').value=$('retrieval').value;sync();modal.close();toast(cap(settings.task)+' · '+cap($('mode').value)+' · Top '+settings.k);
 };
}
$('settings').onclick=$('tune').onclick=showSettings;
function docIcon(d){return '<span class="badge '+d.type+'">'+icon(d.type==='pdf'?'pdf':'file')+'</span>'}
function showLibrary(){
 const total=docs.reduce((a,d)=>a+d.passages,0);
 $('count').textContent=loaded?docs.length:'–';
 $('files').innerHTML=docs.map(d=>'<button data-doc="'+d.id+'"><span class="'+d.type+'">'+icon(d.type==='pdf'?'pdf':'file')+'</span><span class="truncate">'+esc(d.filename)+'</span></button>').join('')||'<button data-upload>'+icon('upload')+'Add a file</button>';
 $('library').innerHTML='<h1>Document library</h1><p class="sub">'+(loaded?size(docs.length,'document')+' · '+size(total,'indexed passage'):'Library unavailable')+'</p>'+
 '<button class="drop" data-upload>'+icon('upload')+'Drop a file here or browse<small>PDF or UTF-8 TXT · up to 10 MiB</small></button>'+
 docs.map(d=>'<button class="doc" data-doc="'+d.id+'">'+docIcon(d)+'<div>'+esc(d.filename)+'<small>'+size(d.passages,'passage')+' · '+esc(d.created_at)+' UTC</small></div>'+icon('right')+'</button>').join('');
 $('subtitle').textContent=!loaded?'Check the local API connection.':docs.length?'Get answers with citations from '+size(docs.length,'document')+' in your library.':'Upload a PDF or text file to start asking questions.';
 const samples=docs.some(d=>d.filename==='CS301.pdf');
 const prompts=samples?['What is a deadlock?','How can I prevent circular wait?','Give an example of a deadlock.']:['What is the main topic?','What key terms are defined?','Give an example from the text.'];
 $('ideas').innerHTML=docs.length?'<div class="eyebrow">Suggested questions</div><div class="cards">'+prompts.map((q,i)=>'<button data-suggest="'+esc(q)+'"><span class="cardTop"><span class="badge">'+icon(['book','shield','bulb'][i])+'</span>'+icon('go')+'</span>'+esc(q)+'</button>').join('')+'</div>':loaded?'<button class="drop" data-upload>'+icon('upload')+'Add your first document</button>':'<button id="retry">Retry connection</button>';
 if($('retry'))$('retry').onclick=refresh;
}
async function refresh(){
 try{docs=await api('/documents');loaded=true}catch(e){loaded=false;toast(e.message)}
 showLibrary();
}
function uploadDialog(){
 closeMenu();
 if(busy)return toast('Wait for the current request to finish.');
 dialog('Upload document','<button class="drop" id="browse">'+icon('upload')+'Drop a file here or browse<small>PDF or UTF-8 TXT · up to 10 MiB</small></button><p class="muted">VectorBase extracts text and indexes it locally with Nomic.</p>');
 $('browse').onclick=()=>$('file').click();
}
$('file').onchange=()=>{const f=$('file').files[0];$('file').value='';if(f)upload(f)};
document.addEventListener('dragover',e=>e.preventDefault());
document.addEventListener('drop',e=>{
 e.preventDefault();
 if(!e.target.closest('.drop'))return;
 if(e.dataTransfer.files.length!==1)return toast('Drop one file at a time.');
 upload(e.dataTransfer.files[0]);
});
async function upload(f){
 if(busy)return;
 if(!/\.(pdf|txt)$/i.test(f.name)||!f.size||f.size>10485760){
  dialog('Check your file','Choose a nonempty PDF or TXT file up to 10 MiB.<div class="actions"><button data-upload>Choose another file</button></div>');return;
 }
 busy=true;
 dialog('Indexing document','<p class="loading">'+esc(f.name)+'</p><p class="sub">Generating embeddings locally. You can close this window.</p>');
 const original=$('dialogTitle');
 try{
  const form=new FormData();form.append('file',f);
  const d=await api('/documents',{method:'POST',body:form});
  if($('dialogTitle')===original)modal.close();
  await refresh();toast(d.filename+' · '+size(d.passages,'passage')+' indexed');
 }catch(e){
  if(modal.open&&$('dialogTitle')===original)dialog('Upload failed',esc(e.message)+'<div class="actions"><button data-upload>Try another file</button></div>');
  else toast(e.message);
 }finally{busy=false}
}
function highlighted(text,quote){
 if(!quote)return esc(text);
 const normalized=text.replace(/\s+/g,' '), at=normalized.indexOf(quote);
 if(at<0)return esc(text);
 return esc(normalized.slice(0,at))+'<mark>'+esc(quote)+'</mark>'+esc(normalized.slice(at+quote.length));
}
async function preview(id,pid,quote,offset=0){
 closeMenu();dialog('Source preview','<p class="loading">Loading passages…</p>',true);
 const original=$('dialogTitle');
 try{
  let d;
  do{
   d=await api('/documents/'+id+'?limit=20&offset='+offset);
   if(!modal.open||original!==$('dialogTitle'))return;
   if(!pid||d.chunks.some(c=>c.id===pid)||offset+20>=d.passages)break;
   offset+=20;
  }while(true);
  dialog(d.filename,'<p class="muted">'+size(d.passages,'passage')+' · Extracted text</p>'+d.chunks.map(c=>
   '<div class="chunk" id="chunk'+c.id+'"><small>Passage '+c.id+' · '+(c.page?'Page '+c.page:'Lines '+c.first_line+'–'+c.last_line)+'</small><p>'+highlighted(c.text,c.id===pid?quote:null)+'</p></div>').join('')+
   '<div class="actions"><button class="danger" id="remove">'+icon('trash')+'Delete document</button><div class="spacer"></div>'+(offset?'<button id="prev">Previous</button>':'')+(offset+20<d.passages?'<button id="next">Next</button>':'')+'</div>',true);
  if(pid)$('chunk'+pid)?.scrollIntoView({block:'center'});
  if($('prev'))$('prev').onclick=()=>preview(id,null,null,offset-20);
  if($('next'))$('next').onclick=()=>preview(id,null,null,offset+20);
  $('remove').onclick=()=>{
   if(busy)return;
   dialog('Delete document?','Remove '+esc(d.filename)+' and its '+size(d.passages,'passage')+' from the library? Saved answers in this tab will remain.<div class="actions"><button id="cancel">Cancel</button><button id="confirm" class="danger">Delete permanently</button></div>');
   $('cancel').onclick=()=>modal.close();
   $('confirm').onclick=async()=>{
    busy=true;$('confirm').disabled=true;
    try{await api('/documents/'+id,{method:'DELETE'});modal.close();await refresh();toast('Document deleted')}
    catch(e){dialog('Deletion failed',esc(e.message))}finally{busy=false}
   };
  };
 }catch(e){if(original===$('dialogTitle'))dialog('Source unavailable',esc(e.message))}
}
document.addEventListener('click',e=>{
 const btn=e.target.closest('button');if(!btn)return;
 if(btn.hasAttribute('data-upload'))uploadDialog();
 if(btn.dataset.doc)preview(Number(btn.dataset.doc));
 if(btn.dataset.suggest){$('question').value=btn.dataset.suggest;$('composer').requestSubmit()}
});
function showTurns(){
 $('chat').classList.toggle('conversation',!!turns.length);
 $('thread').innerHTML=turns.map(({q,r,error,opts},i)=>{
  const label='<div class="user">'+esc(q)+'</div><div class="assistant"><img src="/assets/logo.svg" alt="">VectorBase</div>';
  if(error)return label+'<p class="error">'+esc(error)+'</p>';
  if(!r)return label+'<p class="reply loading">Searching your documents…</p>';
  const sources=r.citations||r.hits;
  const text=esc(r.answer||size(sources.length,'matching passage')).replace(/\[(\d+)\]/g,(match,n)=>sources[n-1]?'<button class="ref" data-source="'+i+','+(n-1)+'">'+match+'</button>':match);
  const timing='Retrieval '+r.retrieval_s.toFixed(2)+' s'+(r.generation_s!=null?' · Generation '+r.generation_s.toFixed(2)+' s':'');
  return label+'<p class="reply">'+text+'</p>'+sources.map((s,j)=>'<button class="source" data-source="'+i+','+j+'"><span class="badge">'+(j+1)+'</span><div>'+esc(s.filename)+' · '+esc(s.location)+'<p>'+esc(s.quote||s.text)+'</p></div>'+icon('go')+'</button>').join('')+
  '<div class="stats">'+icon('time')+timing+' · '+cap(r.mode)+' · Top '+opts.k+(r.model?' · '+esc(r.model):'')+'</div>';
 }).join('');
 $('recent').innerHTML=chats.length?'<div class="sideLabel">This session</div>'+chats.map((c,i)=>'<button data-chat="'+i+'">'+icon('chat')+'<span class="truncate">'+esc(c[0].q)+'</span></button>').join(''):'';
}
$('thread').onclick=e=>{
 const el=e.target.closest('[data-source]');if(!el)return;
 const [i,j]=el.dataset.source.split(','),r=turns[i].r,s=(r.citations||r.hits)[j];
 preview(s.document_id,s.passage_id,s.quote);
};
function openChat(c){
 turns=c;closeMenu();location.hash='chat';$('question').value='';$('error').textContent='';
 showTurns();$('question').focus();window.scrollTo(0,document.body.scrollHeight);
}
$('recent').onclick=e=>{const b=e.target.closest('[data-chat]');if(b)openChat(chats[b.dataset.chat])};
$('new').onclick=()=>openChat([]);
$('question').onkeydown=e=>{
 if(e.key==='Enter'&&!e.shiftKey&&!e.isComposing){e.preventDefault();$('composer').requestSubmit()}
};
$('composer').onsubmit=async e=>{
 e.preventDefault();const q=$('question').value.trim();
 if(!q){$('question').focus();return}
 if(busy)return toast('Wait for the current request to finish.');
 if(!loaded){await refresh();if(!loaded)return}
 if(!docs.length)return uploadDialog();
 if(new TextEncoder().encode(q).length>1000){$('error').textContent='Shorten your question to 1,000 UTF-8 bytes.';return}
 $('error').textContent='';$('question').value='';busy=true;$('send').disabled=true;
 const task=settings.task,opts={question:q,mode:$('mode').value,k:settings.k};
 if(task==='ask')Object.assign(opts,{model:$('model').value,prompt:settings.prompt});
 if(!turns.length)chats.unshift(turns);
 const t={q,opts};turns.push(t);showTurns();window.scrollTo(0,document.body.scrollHeight);
 try{t.r=await api('/'+task,{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(opts)})}
 catch(e){t.error=e.message;check()}
 finally{busy=false;$('send').disabled=false;showTurns();if(view==='chat'&&turns.includes(t))window.scrollTo(0,document.body.scrollHeight)}
};
async function renderBench(tab='engine'){
 const target=$('benchmarks');
 target.innerHTML='<h1>Benchmarks</h1><p class="sub">Saved experiments · VectorBase C++ engine and local RAG</p>';
 try{bench??=await api('/benchmarks')}catch(e){target.insertAdjacentHTML('beforeend','<p class="error">'+esc(e.message)+'</p>');return}
 const titles={engine:'Vector search',rag:'RAG evaluation',optimization:'Optimization'};
 const rows=bench[tab],engine=tab==='engine',opt=tab==='optimization';
 const intro=engine?'1,000 real 768D embeddings · 20 questions · cosine similarity':opt?'16 tuning questions and 12 new questions · hybrid retrieval':'16 questions · 12 answerable and 4 unsupported · Qwen 2.5 1.5B';
 const headings=engine?['Algorithm','Recall@5','Median','p95','Speedup']:['Configuration','Strict success','Cited answers','Withheld','Median'];
 const body=rows.map(r=>{
  const rate=engine?+r.recall_pct:100*r.passed/r.n;
  const values=engine?[r.method,(r.p50_us/1000).toFixed(3)+' ms',(r.p95_us/1000).toFixed(3)+' ms',Number(r.speedup).toFixed(2)+'×']:
  [opt?cap(r.stage)+' · '+r.variant+' (k='+r.k+')':cap(r.mode),r.grounded+'/'+r.answerable,r.withheld+'/'+r.unsupported,Number(r.median_s).toFixed(2)+' s'];
  return '<tr><td>'+esc(values.shift())+'</td><td>'+Number(rate.toFixed(1))+'%<div class="bar"><i style="width:'+rate+'%"></i></div></td>'+values.map(x=>'<td>'+esc(x)+'</td>').join('')+'</tr>';
 }).join('');
 target.innerHTML+='<div class="tabs">'+Object.entries(titles).map(([k,v])=>'<button data-tab="'+k+'" class="'+(k===tab?'chosen':'')+'">'+v+'</button>').join('')+'</div><div class="panel"><h2>'+titles[tab]+'</h2><p class="muted">'+intro+'</p>'+(rows.length?'<table><thead><tr>'+headings.map(h=>'<th>'+h+'</th>').join('')+'</tr></thead><tbody>'+body+'</tbody></table><p class="muted">'+(engine?'Recall measures agreement with exact search. Timing excludes embedding and model generation. HNSW numbers indicate efSearch.':'Strict success counts matching answers with only relevant citations and correctly withheld unsupported answers. Timings include generation.')+'</p>':'<p>Saved results are unavailable.</p>')+'</div>';
 target.querySelectorAll('[data-tab]').forEach(b=>b.onclick=()=>renderBench(b.dataset.tab));
}
sync();route();check();refresh();
