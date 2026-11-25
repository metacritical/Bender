// AI-authored single-threaded port of k-nucleotide.ben.
import * as fs from 'node:fs';
const raw = fs.readFileSync(0, 'utf8');
let bases = '', inThree = false;
for (const line of raw.split('\n')) { if (line.startsWith('>')) inThree = line.startsWith('>THREE'); else if (inThree) bases += line; }
bases = bases.toUpperCase();
function count(k) { const table = new Map(); for(let i=0;i<=bases.length-k;i++) { const key=bases.slice(i,i+k); table.set(key,(table.get(key)||0)+1); } return table; }
function frequencies(k) { const table=count(k); let total=0; for(const v of table.values()) total+=v; return [...table].sort((a,b)=>b[1]-a[1] || (a[0]<b[0]?-1:a[0]>b[0]?1:0)).map(([s,v])=>s+' '+(100*(v/total)).toFixed(3)).join('\n'); }
let out=frequencies(1)+'\n\n'+frequencies(2)+'\n\n';
for(const p of ['GGT','GGTA','GGTATT','GGTATTTTAATT','GGTATTTTAATTTATAGT']) out+=(count(p.length).get(p)||0)+'\t'+p+'\n';
fs.writeSync(1,out);
