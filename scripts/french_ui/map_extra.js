const c=require("/app/out/lib/cdnIndex.js"),fs=require("fs"),o=require("/app/out/lib/orderedmap.js"),cc=require("/app/out/i18n/cells.js");
const ix=c.CdnIndex.build("/cdn/en"),lg=n=>c.digestPath(n).slice(18),B=["upload","android_upload","medium_upload","android_medium_upload"];
const bz=fs.readFileSync("/w/build/bundle_names.txt","utf8");
const src=JSON.parse(fs.readFileSync("/w/cdn_files_fr/sources.json"));
const find=p=>{const h=lg(p);const r=B.filter(b=>ix.entryByMember(`production/${b}/${h}`)).map(b=>`production/${b}/${h}`);if(bz.includes("bundle/"+h))r.push("production/bundle/"+h);return r};
const dim=b=>b.length>24?b.readUInt32BE(16)+"x"+b.readUInt32BE(20):"";
fs.mkdirSync("/w/build/extra",{recursive:true});const out={};
for(const p of Object.keys(src).sort()){const fb=ix.readMember(src[p]);const e=out[p]={fr:src[p],t:{}};
 for(const s of ["","_en"]){const q=p.replace(/_fr(?=[./])/,s);for(const m of find(q)){const b=m.includes("/bundle/")?null:ix.readMember(m);e.t[m]={path:q,size:b&&b.length,dim:b&&p.endsWith("png")?dim(b):undefined,same:b&&b.equals(fb)};if(b)fs.writeFileSync("/w/build/extra/"+m.replace(/\//g,"_"),b)}}
 fs.writeFileSync("/w/build/extra/"+src[p].replace(/\//g,"_"),fb);
 console.log(p.slice(0,70),fb.length,p.endsWith("png")?dim(fb):"",Object.entries(e.t).map(([m,v])=>m.split("/").slice(1,3).join("/")+(v.path.includes("_en")?"[en]":"[-]")+v.size+(v.dim?" "+v.dim:"")+(v.same?" SAME":"")).join(" | ")||"NO TARGET");}
fs.writeFileSync("/w/build/extra/map.json",JSON.stringify(out,null,1));
