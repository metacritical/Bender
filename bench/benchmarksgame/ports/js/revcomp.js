// AI-authored single-threaded port of revcomp.ben.
import * as fs from 'node:fs';
const data=fs.readFileSync(0,'utf8');
const table={}; const from='ACGTUMRWSYKVHDBN', to='TGCAAKYWSRMBDHVN';
for(let i=0;i<from.length;i++) { table[from[i]]=to[i]; table[from[i].toLowerCase()]=to[i]; }
let out='', bases='', active=false;
function flush() { let col=0; for(let i=bases.length-1;i>=0;i--) { out+=table[bases[i]]||bases[i]; if(++col===60) {out+='\n'; col=0;} } if(col) out+='\n'; bases=''; }
for(const line of data.split('\n')) { if(line.startsWith('>')) { if(active) flush(); active=true; out+=line+'\n'; } else bases+=line; }
if(active) flush(); fs.writeSync(1,out);
