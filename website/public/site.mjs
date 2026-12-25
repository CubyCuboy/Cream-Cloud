import {fetchCatalog,validateCheckpoint,CHANNELS} from './catalog.mjs';

const names={wiiu:'Wii U',android:'Android',windows:'Windows'};
const requirements={wiiu:'Aroma · WUHB',android:'Android 8.0 o posterior · APK',windows:'Escritorio · MSI'};
const verbs={wiiu:'Descargar WUHB',android:'Descargar APK',windows:'Descargar MSI'};
const cards=document.getElementById('download-cards'), history=document.getElementById('release-history');
const banner=document.getElementById('catalog-banner'), status=document.getElementById('catalog-status');
const retry=document.getElementById('catalog-retry'), filter=document.getElementById('history-filter'), historyStatus=document.getElementById('history-status');
const checkpointKey='creamcloud-public-catalog-checkpoint-v1';
let inFlight=false;
const el=(tag,css,value)=>{
  const node=document.createElement(tag);
  if(css)node.className=css;
  if(value!==undefined)node.textContent=value;
  return node;
};
function formatBytes(n){
  if(n<1000)return n+' B';
  for(const [scale,unit] of [[1e9,'GB'],[1e6,'MB'],[1e3,'KB']])if(n>=scale)
    return new Intl.NumberFormat('es',{maximumFractionDigits:1}).format(n/scale)+' '+unit;
}
function fileLink(release,title=verbs[release.platform]){
  const link=el('a','button button-primary',title);
  link.href=release.href;
  link.dataset.verifiedDownload='';
  link.setAttribute('aria-label',title+' '+names[release.platform]+' '+release.version);
  const arrow=el('span','', '↓');arrow.setAttribute('aria-hidden','true');link.append(arrow);
  return link;
}
function platformHead(platform){
  const head=el('div','platform-head'), icon=el('span','platform-symbol '+platform+'-symbol');
  icon.setAttribute('aria-hidden','true');icon.append(el('span'));
  const label=el('div');label.append(el('h3','',names[platform]),el('p','',requirements[platform]));
  head.append(icon,label);return head;
}
function hashDetails(release){
  const detail=el('details'), summary=el('summary','','SHA-256 del archivo');
  const hash=el('code','hash-box',release.sha256);
  detail.append(summary,hash);return detail;
}
function blankCards(message){
  const list=document.createDocumentFragment();
  for(const platform of CHANNELS){
    const card=el('article','download-card');
    card.append(platformHead(platform),el('p','download-wait',message));list.append(card);
  }
  cards.replaceChildren(list);
}
function renderCards(catalog){
  const list=document.createDocumentFragment();
  for(const platform of CHANNELS){
    const card=el('article','download-card');
    card.append(platformHead(platform));
    const release=catalog.channels[platform][0];
    if(release){
      const version=el('p','download-version',release.label);
      card.append(version,el('p','download-version-meta',formatBytes(release.bytes)+(release.build?' · Build '+release.build:'')),fileLink(release),hashDetails(release));
    }else card.append(el('p','download-wait','No hay una versión publicada para esta plataforma.'));
    list.append(card);
  }
  cards.replaceChildren(list);
}
function renderHistory(catalog){
  const list=document.createDocumentFragment();
  for(const platform of CHANNELS){
    const releases=catalog.channels[platform], group=el('section','history-group');
    group.dataset.platform=platform;
    const title=el('h3','',names[platform]+' ');
    title.append(el('span','history-count',releases.length+' versiones'));
    group.append(title);
    for(let i=0;i<releases.length;i++){
      const release=releases[i], detail=el('details','history-release'), summary=el('summary','',release.label);
      summary.append(el('span','release-detail',(i===0?'Más reciente · ':'')+formatBytes(release.bytes)));
      const notes=el('p','history-notes',release.notes.trim()||'Sin notas en esta publicación.');
      const actions=el('div','release-actions');actions.append(fileLink(release),el('span','',release.file));
      detail.append(summary,notes,actions,hashDetails(release));group.append(detail);
    }
    if(!releases.length)group.append(el('p','','No hay versiones publicadas.'));
    list.append(group);
  }
  history.replaceChildren(list);
  filter.disabled=false;
  applyFilter();
}
function applyFilter(){
  const choice=filter.value;
  for(const group of history.children)group.hidden=choice!=='all'&&choice!==group.dataset.platform;
}
function readCheckpoint(){
  try{return JSON.parse(localStorage.getItem(checkpointKey)||'null');}catch{return null;}
}
function saveCheckpoint(value){
  try{localStorage.setItem(checkpointKey,JSON.stringify(value));}catch{/* Verification still works without persistent storage. */}
}
function updateState(state,message){
  banner.dataset.state=state;status.textContent=message;
  cards.setAttribute('aria-busy',String(state==='loading'));
  history.setAttribute('aria-busy',String(state==='loading'));
  retry.hidden=state!=='error';
}
async function refresh(){
  if(inFlight)return;inFlight=true;
  const controller=new AbortController(),timer=setTimeout(()=>controller.abort(),14000);
  blankCards('Verificando versión…');history.replaceChildren();filter.disabled=true;
  historyStatus.textContent='Comprobando las notas oficiales…';
  updateState('loading','Comprobando el catálogo oficial…');
  try{
    const catalog=await fetchCatalog({signal:controller.signal});
    saveCheckpoint(validateCheckpoint(catalog,readCheckpoint()));
    renderCards(catalog);renderHistory(catalog);
    const date=new Intl.DateTimeFormat('es',{dateStyle:'medium',timeZone:'UTC'}).format(new Date(catalog.publishedAt*1000));
    updateState('verified','Catálogo firmado verificado · Publicación '+date+' (UTC) · Secuencia '+catalog.sequence);
    historyStatus.textContent='Versiones verificadas, ordenadas de la más nueva a la más antigua. Abre una fila para consultar las notas.';
  }catch(error){
    // In particular, never retain links or versions from an unsuccessful refresh.
    blankCards('Descarga no disponible hasta verificar el catálogo.');
    history.replaceChildren();filter.disabled=true;
    historyStatus.textContent='No se pudo verificar el historial de versiones.';
    const detail=error?.name==='CatalogError'?error.message:'No se pudo cargar o comprobar el catálogo.';
    updateState('error',detail+' No se mostrarán enlaces de descarga hasta volver a verificarlo.');
  }finally{clearTimeout(timer);inFlight=false;}
}
retry.addEventListener('click',refresh);
filter.addEventListener('change',applyFilter);
refresh();
