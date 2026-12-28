const key='tala.fm1.simulator.v1';
const ids=Array.from({length:30},(_,i)=>String(i+1));
export const maxFileSize=512*1024;

// Cover even empty slots so a truncated backup cannot silently clear saves.
function checksum(text){
  let crc=-1;
  for(let i=0;i<text.length;i++){
    crc^=text.charCodeAt(i);
    for(let b=0;b<8;b++)crc=(crc>>>1)^((crc&1)?0xedb88320:0);
  }
  return (~crc)>>>0;
}
function encode(store){
  const objects=Object.fromEntries(ids.map(id=>[id,store[id]??[]]));
  return JSON.stringify({format:key,objects,crc32:checksum(JSON.stringify(objects))});
}
function decode(raw){
  const invalid=Error('Invalid or damaged TĀLA simulator backup.');
  if(raw.length>maxFileSize)throw invalid;
  let data;
  try{data=JSON.parse(raw);}catch{throw invalid;}
  const objects=data?.objects;
  if(data?.format!==key || !objects || Array.isArray(objects) || Object.keys(objects).length!==ids.length)throw invalid;
  const store={};
  for(const id of ids){
    const bytes=objects[id];
    if(!Array.isArray(bytes)||bytes.length>3840||bytes.some(n=>!Number.isInteger(n)||n<0||n>255))throw invalid;
    if(bytes.length)store[id]=bytes;
  }
  // Require our exact envelope, including checksum; reject duplicate or extra fields.
  if(!Object.keys(store).length || encode(store)!==raw.trim())throw invalid;
  return store;
}

export function simulatorSaves(report,player=''){
  // Use the same portable file format, but independent browser slots.
  const storageKey=player?`${key}.rehearsal.${player}`:key;
  let store={}, baseline, damaged=false, restored=false;
  try{
    baseline=localStorage.getItem(storageKey);
    if(baseline!==null)store=decode(baseline);
  }catch(e){
    damaged=true;
    report(`Cannot load browser saves: ${e.message} New saves stay in this tab. Download before leaving.`);
  }
  function write(raw){
    if(localStorage.getItem(storageKey)!==baseline)throw Error('Browser saves changed elsewhere. Reload before replacing them.');
    localStorage.setItem(storageKey,raw);
    if(localStorage.getItem(storageKey)!==raw)throw Error('Could not verify browser saves.');
    baseline=raw;
  }
  return {
    load:()=>store,
    frame(delta){
      if(restored)return;
      try{
        const next={...store};
        let changed=false;
        for(const [id,bytes] of Object.entries(delta)){
          if(id==='0')continue; // Host panel, never part of TĀLA storage.
          if(!ids.includes(id)||!(bytes instanceof Uint8Array)||bytes.length>3840)throw Error('Invalid simulator storage update.');
          if(bytes.length)next[id]=Array.from(bytes);
          else delete next[id];
          changed=true;
        }
        if(!changed)return;
        if(!Object.keys(next).length)throw Error('Refusing to overwrite browser saves with an empty set.');
        store=next;
        if(damaged)throw Error('Original browser saves protected.');
        write(encode(store));
        report('');
      }catch(e){report(`Not saved to browser: ${e.message} Download a backup before leaving.`);}
    },
    backup(){
      if(!Object.keys(store).length)throw Error('No simulator saves to download yet.');
      return encode(store);
    },
    restore(raw,approve){
      const next=decode(raw);
      if(!approve(Object.keys(next).length))return false;
      write(encode(next));
      restored=true; // Ignore queued frames from the old instrument until reload.
      store=next;
      return true;
    }
  };
}
