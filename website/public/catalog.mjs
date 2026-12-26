import { PUBLIC_KEY } from './catalog-key.mjs';

const REPO = 'CubyCuboy/Cream-Cloud';
const RELEASE_BASE = 'https://github.com/' + REPO + '/releases';
const MAX_ENVELOPE = 512 * 1024;
const MAX_SEQUENCE = 2_147_483_647;
const MAX_WIIU = 192 * 1024 * 1024;
const MAX_COMPANION = 1_073_741_824;
const HEX = /^[a-f0-9]{64}$/;
const PART = '(?:0|[1-9][0-9]{0,7})';
const SEMVER = new RegExp('^(' + PART + ')\\.(' + PART + ')(?:\\.(' + PART + '))?$');
const WIIU_TAG = new RegExp('^wiiu-v(' + PART + ')\\.(' + PART + ')\\.(' + PART + ')(?:-fix([1-9][0-9]{0,2}))?$');
const COMPANION_TAG = /^android-windows-v(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)$/;
const utf8 = new TextDecoder('utf-8', {fatal:true, ignoreBOM:true});
const encoder = new TextEncoder();
const SECRET = /-----BEGIN [^\r\n]*PRIVATE KEY-----|(?:gh[pousr]_|github_pat_)[A-Za-z0-9_]{20,}/i;
const CHANNELS = ['wiiu','android','windows'];
export { RELEASE_BASE, CHANNELS, MAX_ENVELOPE };
export class CatalogError extends Error { constructor(message) { super(message); this.name='CatalogError'; } }
function require(ok, message) { if(!ok) throw new CatalogError(message); }
const integer=(value,min,max)=>Number.isSafeInteger(value)&&value>=min&&value<=max;
const object=(value)=>value!==null && typeof value==='object' && !Array.isArray(value);
function fields(obj,expected) {
  require(object(obj)&&Object.keys(obj).length===expected.length&&expected.every(key=>Object.hasOwn(obj,key)), 'Formato de catálogo desconocido.');
}
function text(value,max) {
  require(typeof value==='string'&&encoder.encode(value).length<=max&&!/[\u0000-\u0008\u000B\u000C\u000E-\u001F]/.test(value)&&!SECRET.test(value),'Texto de catálogo inválido.');
  return value;
}

// JSON.parse accepts repeated keys. Reject ambiguity before any verification or rendering.
export function strictJSON(source) {
  require(typeof source==='string'&&source.length<=MAX_ENVELOPE,'El catálogo excede el límite.');
  let i=0;
  const ws=()=>{ while(i<source.length&&/[ \t\r\n]/.test(source[i]))i++; };
  const need=(c)=>{ws(); require(source[i]===c,'JSON inválido.'); i++;};
  const string=()=>{
    ws();const start=i;require(source[i++]==='"','JSON inválido.');
    while(i<source.length){
      const c=source[i++];
      if(c==='"'){try{return JSON.parse(source.slice(start,i));}catch{throw new CatalogError('Cadena JSON inválida.');}}
      if(c==='\\'){require(i<source.length,'Escape JSON inválido.');i++;}
      else require(c.charCodeAt(0)>=32,'Carácter JSON inválido.');
    }
    throw new CatalogError('Cadena JSON incompleta.');
  };
  const value=(depth)=>{
    require(depth<=12,'JSON demasiado profundo.');ws();
    if(source[i]==='{'){
      i++;const out=Object.create(null),keys=new Set();ws();
      if(source[i]==='}'){i++;return out;}
      while(true){
        const key=string();require(!keys.has(key),'Campo JSON duplicado.');keys.add(key);
        need(':');out[key]=value(depth+1);ws();
        if(source[i]==='}'){i++;return out;}need(',');
      }
    }
    if(source[i]==='['){
      i++;const out=[];ws();
      if(source[i]===']'){i++;return out;}
      while(true){require(out.length<128,'Lista de catálogo demasiado extensa.');out.push(value(depth+1));ws();
        if(source[i]===']'){i++;return out;}need(',');}
    }
    if(source[i]==='"')return string();
    for(const [token,result] of [['true',true],['false',false],['null',null]])if(source.startsWith(token,i)){i+=token.length;return result;}
    const raw=/^-?(?:0|[1-9][0-9]*)(?:\.[0-9]+)?(?:[eE][+-]?[0-9]+)?/.exec(source.slice(i));
    require(raw!==null,'Valor JSON inválido.');
    // Protocol numeric fields are exact integers, not 1.0, 1e0 or -0.
    require(/^(?:0|[1-9][0-9]{0,15})$/.test(raw[0]),'Número de catálogo inválido.');
    const n=Number(raw[0]);require(Number.isSafeInteger(n),'Número fuera de rango.');i+=raw[0].length;return n;
  };
  const result=value(0);ws();require(i===source.length,'Datos adicionales después del JSON.');return result;
}

function canonicalBase64(encoded) {
  require(typeof encoded==='string'&&encoded.length>0&&encoded.length<=MAX_ENVELOPE&&encoded.length%4===0&&/^[A-Za-z0-9+/]+={0,2}$/.test(encoded),'Base64 inválido.');
  let decoded;try{decoded=atob(encoded);}catch{throw new CatalogError('Base64 inválido.');}
  require(btoa(decoded)===encoded,'Base64 no canónico.');
  return Uint8Array.from(decoded,c=>c.charCodeAt(0));
}
const hex=(bytes)=>Array.from(bytes,b=>b.toString(16).padStart(2,'0')).join('');
async function hash(bytes,crypto) { return hex(new Uint8Array(await crypto.subtle.digest('SHA-256',bytes))); }
function versionParts(version) {
  const match=typeof version==='string'&&version.length<=32?SEMVER.exec(version):null;
  require(match,'Versión no válida.');
  return [Number(match[1]),Number(match[2]),Number(match[3]||0),0];
}
function compareParts(a,b) { for(let i=0;i<4;i++)if(a[i]!==b[i])return a[i]-b[i];return 0; }
export function compareReleases(a,b) { return compareParts(a.parts,b.parts)||(a.build||0)-(b.build||0); }
function safeAsset(name,ext) {
  require(typeof name==='string'&&new RegExp('^[A-Za-z0-9][A-Za-z0-9._-]{0,90}\\.'+ext+'$').test(name)&&!name.includes('..'),'Nombre de paquete no válido.');
  return name;
}
function canonicalAsset(tag,file,url) {
  const expected=RELEASE_BASE+'/download/'+tag+'/'+file;
  const parsed=new URL(expected);
  require(parsed.protocol==='https:'&&parsed.hostname==='github.com'&&parsed.port===''&&!parsed.username&&!parsed.password&&
    parsed.pathname==='/'+REPO+'/releases/download/'+tag+'/'+file&&!parsed.search&&!parsed.hash,'Enlace de descarga no permitido.');
  require(url===undefined||typeof url==='string'&&url===expected,'El enlace no pertenece al repositorio oficial.');
  return expected;
}
function wiiuRelease(entry) {
  fields(entry,['tag_name','draft','prerelease','body','assets']);
  const tag=entry.tag_name,match=typeof tag==='string'?WIIU_TAG.exec(tag):null;
  require(match&&tag.length<38&&entry.draft===false&&entry.prerelease===false,'Publicación de Wii U no válida.');
  require(Array.isArray(entry.assets)&&entry.assets.length===1,'Paquete de Wii U inválido.');
  const asset=entry.assets[0];fields(asset,['name','size','digest','browser_download_url']);
  const version=tag.slice(6),file=safeAsset(asset.name,'wuhb');
  require(file==='Cream-Cloud-WiiU-'+version+'.wuhb'&&integer(asset.size,64,MAX_WIIU)&&typeof asset.digest==='string'&&/^sha256:[a-f0-9]{64}$/.test(asset.digest),'Metadatos de WUHB inválidos.');
  return {platform:'wiiu',tag,version,parts:match.slice(1).map(n=>Number(n||0)),build:0,label:version.replace(/-fix([0-9]+)$/,' Fix $1'),notes:text(entry.body,16384),file,bytes:asset.size,sha256:asset.digest.slice(7),href:canonicalAsset(tag,file,asset.browser_download_url)};
}
function companionRelease(entry,target) {
  fields(entry,['version','build','label','notes','file','bytes','sha256','tag']);
  const {version,build,label,notes,tag}=entry,parts=versionParts(version);
  require(integer(build,1,MAX_SEQUENCE),'Build de aplicación no válida.');
  if(target==='windows')require(version.split('.').length===3&&parts.slice(0,3).every(n=>n<=999)&&parts[0]*1e6+parts[1]*1e3+parts[2]===build,'MSI no corresponde a su versión.');
  require(typeof tag==='string'&&(tag==='creamcloud-preview'||COMPANION_TAG.test(tag)&&tag==='android-windows-v'+version),'Canal de publicación no válido.');
  require(typeof label==='string'&&/^[A-Za-z0-9 ._-]{1,48}$/.test(label),'Etiqueta no válida.');
  require(typeof notes==='string'&&notes.length<=4000,'Notas demasiado extensas.');
  const file=safeAsset(entry.file,target==='android'?'apk':'msi');
  require(integer(entry.bytes,1,MAX_COMPANION)&&typeof entry.sha256==='string'&&HEX.test(entry.sha256),'Metadatos del paquete no válidos.');
  return {platform:target,tag,version,parts,build,label,notes:text(notes,12000),file,bytes:entry.bytes,sha256:entry.sha256,href:canonicalAsset(tag,file)};
}
export function validatePayload(payload) {
  fields(payload,['channels','publishedAt','schema','sequence']);
  require(payload.schema===1&&integer(payload.sequence,1,MAX_SEQUENCE)&&integer(payload.publishedAt,1,253_402_300_799),'Secuencia o esquema no válido.');
  fields(payload.channels,CHANNELS);
  const channels={};
  for(const target of CHANNELS) {
    const entries=payload.channels[target],cap=target==='wiiu'?30:21;
    require(Array.isArray(entries)&&entries.length<=cap,'Historial de plataforma no válido.');
    const releases=entries.map(entry=>target==='wiiu'?wiiuRelease(entry):companionRelease(entry,target));
    const versions=new Set(),assets=new Set();
    for(const entry of releases){
      const identity=target==='wiiu'?entry.tag:entry.build;
      require(!versions.has(identity)&&!assets.has(entry.href),'Versión o paquete duplicado.');
      versions.add(identity);assets.add(entry.href);
      // Version 1.1 is announced only by a later, authentically signed catalog.
      require(payload.sequence>=2||compareParts(entry.parts,[1,1,0,0])<0,'La versión 1.1 requiere una publicación posterior.');
    }
    // Compute the newest actual version, rather than trusting array order or
    // lexicographic labels ("0.10" > "0.9"; Fix 10 > Fix 2).
    channels[target]=releases.sort((a,b)=>compareReleases(b,a));
  }
  return {sequence:payload.sequence,publishedAt:payload.publishedAt,channels};
}

export async function verifyEnvelope(raw,crypto=globalThis.crypto) {
  require(raw instanceof Uint8Array&&raw.byteLength>0&&raw.byteLength<=MAX_ENVELOPE,'El documento excede el límite de verificación.');
  require(crypto?.subtle,'Este navegador necesita HTTPS y Web Crypto para verificar descargas.');
  const outer=strictJSON(utf8.decode(raw));fields(outer,['schema','alg','keyId','payload','signature']);
  require(outer.schema===1&&outer.alg==='RS256'&&outer.keyId===PUBLIC_KEY.keyId,'Clave o esquema no reconocidos.');
  const payload=canonicalBase64(outer.payload),signature=canonicalBase64(outer.signature),spki=canonicalBase64(PUBLIC_KEY.publicKeySpkiBase64);
  require(signature.byteLength===384&&await hash(spki,crypto)===PUBLIC_KEY.keyId,'Firma o clave de catálogo inválida.');
  const key=await crypto.subtle.importKey('spki',spki,{name:'RSASSA-PKCS1-v1_5',hash:'SHA-256'},false,['verify']);
  require(key.algorithm.modulusLength===3072&&hex(key.algorithm.publicExponent)==='010001','Tipo de clave inesperado.');
  require(await crypto.subtle.verify({name:'RSASSA-PKCS1-v1_5'},key,signature,payload),'La firma del catálogo no es válida.');
  const catalog=validatePayload(strictJSON(utf8.decode(payload)));
  return {...catalog,fingerprint:await hash(payload,crypto)};
}

export function validateCheckpoint(catalog,previous) {
  if(previous&&integer(previous.sequence,1,MAX_SEQUENCE)&&integer(previous.publishedAt,1,253_402_300_799)&&HEX.test(previous.fingerprint)) {
    require(catalog.sequence>=previous.sequence&&catalog.publishedAt>=previous.publishedAt,'El catálogo es anterior al ya verificado.');
    require(catalog.sequence!==previous.sequence||catalog.fingerprint===previous.fingerprint,'La misma secuencia contiene datos distintos.');
  }
  return {sequence:catalog.sequence,publishedAt:catalog.publishedAt,fingerprint:catalog.fingerprint};
}
export async function fetchCatalog({fetchImpl=globalThis.fetch,origin=globalThis.location?.origin,crypto=globalThis.crypto,signal}={}) {
  require(typeof origin==='string'&&origin!=='null','Abre el sitio mediante HTTPS o localhost.');
  const url=new URL('/updates.json',origin);
  const response=await fetchImpl(url.href,{cache:'no-store',credentials:'omit',redirect:'error',signal,headers:{Accept:'application/json'}});
  require(response.ok&&response.url===url.href&&!response.redirected,'No se pudo obtener el catálogo oficial.');
  require(/^application\/json\b/i.test(response.headers.get('content-type')||''),'El servidor no devolvió un catálogo JSON.');
  const length=response.headers.get('content-length');
  require(!length||Number(length)<=MAX_ENVELOPE,'El documento excede el límite de verificación.');
  require(response.body?.getReader,'No se pudo leer el catálogo.');
  const reader=response.body.getReader(),parts=[];let n=0;
  try{
    while(true){const {done,value}=await reader.read();if(done)break;n+=value.byteLength;
      require(n<=MAX_ENVELOPE,'El documento excede el límite de verificación.');parts.push(value);}
  }catch(error){try{await reader.cancel();}catch{}throw error;}
  finally{reader.releaseLock();}
  const raw=new Uint8Array(n);let offset=0;
  for(const part of parts){raw.set(part,offset);offset+=part.byteLength;}
  return verifyEnvelope(raw,crypto);
}
