const fs=require("fs");
const o=require("/app/out/lib/orderedmap.js"),c=require("/app/out/i18n/cells.js"),{checkTranslation}=require("/app/out/lib/i18n/checker.js"),{writeZip}=require("/app/out/lib/zipWriter.js");
const J=f=>JSON.parse(fs.readFileSync(f));
const other=/[\u3040-\u30ff\u4e00-\u9fff\uac00-\ud7af\u1100-\u11ff\u3130-\u318f\u0e00-\u0e7f]/;
const strip=s=>s.replace(/<[^>]*>/g," ").replace(/::.*?::/g," ").replace(/&nbsp;/g," ");
const norm=s=>strip(s).toLowerCase().replace(/[^\p{L}\p{N}]+/gu," ").trim();
const ws=s=>s.replace(/\s+/g," ").trim().toLowerCase();
const enW=/\b(the|with|and|you|your|of|will|is|are|while|when|from|has|have|to|for|this|that|not|be|been|by|units?|each|more|than|per|enemy|enemies|granted|end condition|all|cannot|skills?|times?)\b/i;
const frW=/[àâçéèêëîïôûùœ]|\b(le|la|les|un|une|des|du|de|et|ou|vous|votre|vos|avec|dans|sur|pour|par|est|sont|pas|ne|au|aux|ce|cette|ces|que|qui|en|se|sa|son|ses|il|elle)\b|\b[dlnsjcq]['’]/i;
function lang(fr,en){ if(!fr||!strip(fr).match(/\p{L}/u))return "none"; if(other.test(fr))return "other-script";
 if(norm(fr)===norm(en))return "same-as-en"; if(enW.test(strip(fr))&&!frW.test(strip(fr)))return "english"; return "fr"; }
const MANUAL=new Set(["party_name_recommended_to_be_used","recommended_party_dialog_header","shop_top_list_special_character_exchange_campaign","quest_unselectable_reason_message_multi_ranking_event_quest_clear","quest_unselectable_reason_message_single_advent_event_quest_clear","quest_unselectable_reason_message_single_ranking_event_quest_clear","quest_unselectable_reason_message_single_story_event_quest_clear","upgrade_equipment_ability_soul_generate_result_dialog_description"]);
const frag=k=>/^(ability_description|field_cancel_trigger|common_ability|skill_description|ability_content|ability_trigger)/.test(k);
const withFrag=process.argv.includes("--fragments");
function run(name,cands){
 const buf=fs.readFileSync(`/w/build/${name}.bin`),rows=J(`/w/build/${name}.json`),stat={},patches=[],rep={applied:{},skipped:{}};
 const hit=x=>stat[x]=(stat[x]??0)+1; let fr1=0,fr0=0;
 for(const [k,r] of Object.entries(rows)){ if(!(r[2]??"").trim())continue;
  let why="no-french",text;
  for(const cand of cands(k,r)){ if(!cand)continue; const l=lang(cand.fr,cand.en); if(l!=="fr"){why=l;continue}
   if(ws(cand.en)!==ws(r[2])&&!MANUAL.has(k)){why="english-changed";continue}
   const e=checkTranslation(r[2],cand.fr,{kind:"text"}).filter(i=>i.severity==="error"); if(e.length){why="check: "+e[0].rule;rep.skipped[k]={en:r[2],fr:cand.fr,why:e.map(x=>x.message)};continue}
   text=cand.fr;break;}
  if(frag(k)){text?fr1++:fr0++; if(text&&!withFrag){text=undefined;why="ability-fragment"}}
  if(text){patches.push({row:k,col:2,text});rep.applied[k]={en:r[2],fr:text};hit("APPLIED")}else hit(why)}
 const res=c.patchTable(buf,"string/ui_string",patches);
 // verify: only the intended cells differ
 const a=[...c.tableCells(o.decodeOrderedMap(buf),"string/ui_string")],b=[...c.tableCells(o.decodeOrderedMap(res.data),"string/ui_string")];
 const want=new Map(patches.map(p=>[p.row,p.text]));let bad=a.length!==b.length?1:0,d=0;
 a.forEach((x,i)=>{const y=b[i];if(x.row!==y.row||x.col!==y.col)bad++;else if(x.text!==y.text){d++;if(y.col!==2||want.get(y.row)!==y.text)bad++}});
 console.log(name,stat,"fragments fr/not",fr1,fr0,"| patched",res.applied.length,"cells differ",d,"bad",bad);
 fs.writeFileSync(`/w/build/${name}_report.json`,JSON.stringify(rep,null,1)); if(bad)process.exit(1); return res.data;}
const rec=J("/w/ui_string_fr.json"),b60=J("/w/build/bundle_60.json");
const own=(k,r)=>({fr:r[3],en:r[2]}),old=k=>rec[k+"/0"]&&{fr:rec[k+"/0"].fr,en:rec[k+"/0"].en_then},b6=k=>b60[k]&&{fr:b60[k][3],en:b60[k][2]};
const ui=run("installed_ui",(k,r)=>[old(k),b6(k),own(k,r)]),bu=run("bundle_now",(k,r)=>[b6(k),old(k),own(k,r)]);
// The tutorial's own ui_string (android_upload/18/b5415f) has no French at all, so it is left alone.
const files=[{name:"production/bundle/f9/8338bc2ea31f8b299f4e15117bd4324f7c9dbc",data:bu},{name:"production/upload/d6/88e4a5f7d84cc422357cc8acbdb72817bc8670",data:ui}];
// The tutorial: the CDN ships official *_fr tables that the client never asks for. Their text goes into the
// tables it does load (no suffix and _en); numbers, dates, voices and Korean/English cells stay as they were.
const TM=J("/w/build/tut/map.json"),TC={character_text:[0,2,3,4,5,6,7,8],short_prologue:[1],score_bonus:[0],tutorial_quest:[0],talky:[1],action_skill:[0,1]};
const key=x=>x.row.replace(/_(fr|en)(?=\/|$)/,"")+"|"+x.col,tcells=b=>[...c.tableCells(o.decodeOrderedMap(b),"x")];
let tn=0;const tskip=[];
for(const [n,m] of Object.entries(TM)){ const F=new Map(tcells(fs.readFileSync(`/w/build/tut/${n}.fr`)).map(x=>[key(x),x.text])),cols=TC[n]??[5];
 for(const v of ["plain","en"]){ const buf=fs.readFileSync(`/w/build/tut/${n}.${v}`),src=tcells(buf),P=[];
  for(const x of src){ const t=F.get(key(x)); if(!cols.includes(x.col)||t===undefined||t===x.text||!strip(t).trim())continue;
   if(other.test(t)||t==="Inflicted paralysis"){tskip.push(n+" "+key(x));continue}
   P.push({row:x.row,col:x.col,text:t}); }
  const res=c.patchTable(buf,"x",P),out=tcells(res.data),want=new Map(P.map(p=>[p.row+"|"+p.col,p.text])); let bad=out.length!==src.length?1:0,d=0;
  src.forEach((x,i)=>{const y=out[i],w=want.get(x.row+"|"+x.col)??x.text;if(y.row!==x.row||y.col!==x.col||y.text!==w)bad++;if(y.text!==x.text)d++});
  if(bad||d!==P.length){console.log("BAD",n,v,bad,d,P.length,JSON.stringify(res.skipped??"").slice(0,300));process.exit(1)}
  tn+=v==="en"?d:0; files.push({name:m[v],data:res.data}); }}
console.log("tutorial cells per language file",tn,"skipped",[...new Set(tskip)]);
// More official *_fr files (cdn_files_fr/): 40 loading tips, and the tutorial's boss,
// race, speaker and mana board names. Left out: castle logos, stance, gender, and the assist cut-in are
// identical to English. Movies and effect_kizuna_max are handled by more_fr.py.
const EM=J("/w/build/extra/map.json"),ex=m=>fs.readFileSync("/w/build/extra/"+m.replace(/\//g,"_"));let tips=0,en2=0;
for(const [p,e] of Object.entries(EM)){
 if(/loading_tips/.test(p)){for(const m in e.t){files.push({name:m,data:ex(e.fr)});tips++}continue}
 if(/hud_pause_button_fr\.parts/.test(p)){for(const m in e.t)files.push({name:m,data:ex(e.fr)});continue} // "Quitter"; its frames are in layer1.png
 if(!/general_boss|race_ios|upskill|story_character/.test(p))continue;
 const F=new Map(tcells(ex(e.fr)).map(x=>[key(x),x.text]));
 for(const m in e.t){const buf=ex(m),src=tcells(buf),P=[];
  for(const x of src){const t=F.get(key(x));if(t!==undefined&&t!==x.text&&/\p{L}/u.test(t)&&!other.test(t))P.push({row:x.row,col:x.col,text:t})}
  const res=c.patchTable(buf,"x",P),out=tcells(res.data),want=new Map(P.map(q=>[q.row+"|"+q.col,q.text]));
  if(out.length!==src.length||src.some((x,i)=>out[i].text!==(want.get(x.row+"|"+x.col)??x.text))){console.log("BAD",m);process.exit(1)}
  en2+=P.length;files.push({name:m,data:res.data});}}
// UI sprite sheet: English names pointed at the French pictures (made by the Python scripts here).
for(const f of fs.readdirSync("/w/build/atlas_fr"))files.push({name:f.replace("android_upload","android~upload").replace(/_/g,"/").replace("~","_"),data:fs.readFileSync("/w/build/atlas_fr/"+f)});
if(new Set(files.map(f=>f.name)).size!==files.length){console.log("DUPLICATE MEMBER");process.exit(1)}
console.log("tip images",tips,"extra name cells",en2,"files",files.length);
fs.writeFileSync("/w/FrancaisUI.zip",writeZip(files));
