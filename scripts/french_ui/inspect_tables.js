const fs=require("fs");const o=require("/app/out/lib/orderedmap.js"),c=require("/app/out/i18n/cells.js");
const fr=JSON.parse(fs.readFileSync("/w/ui_string_fr.json"));
const jp=/[\u3040-\u30ff\u4e00-\u9fff]/;
for(const f of ["installed_ui","bundle_now","bundle_60"]){
 const root=o.decodeOrderedMap(fs.readFileSync(`/w/build/${f}.bin`));
 const rows={};for(const x of c.tableCells(root,"string/ui_string"))(rows[x.row]??=[])[x.col]=x.text;
 fs.writeFileSync(`/w/build/${f}.json`,JSON.stringify(rows,null,1));
 const k=Object.keys(rows);let real=0,neu=0;for(const r of k){const v=rows[r];if(v[3]&&v[3]!==v[2]&&v[3]!==v[0]&&!jp.test(v[3])){real++;if(!fr[r+"/0"])neu++}}
 console.log(f,"rows",k.length,"sample",k.slice(0,3),"real fr",real,"not in recovered",neu);
}
let same=0,diff=[],miss=0;const I=JSON.parse(fs.readFileSync("/w/build/installed_ui.json"));
for(const [k,v] of Object.entries(fr)){const r=I[k.replace(/\/0$/,"")];if(!r){miss++;continue}if((r[2]??"").trim()===v.en_then.trim())same++;else diff.push([k,v.en_then,r[2],v.fr])}
console.log({same,changed:diff.length,miss});for(const d of diff)console.log(JSON.stringify(d).slice(0,420));
