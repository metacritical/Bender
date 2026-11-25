// AI-authored single-threaded port of regex-redux.ben. JS RegExp differs from Bender's PEG engine.
import * as fs from 'node:fs';
const raw=fs.readFileSync(0,'utf8');
const bases=raw.replace(/>[^\n]*\n/g,'').replace(/\n/g,'');
const patterns=['agggtaaa|tttaccct','[cgt]gggtaaa|tttaccc[acg]','a[act]ggtaaa|tttacc[agt]t','ag[act]gtaaa|tttac[agt]ct','agg[act]taaa|ttta[agt]cct','aggg[acg]aaa|ttt[cgt]ccct','agggt[cgt]aa|tt[acg]accct','agggta[cgt]a|t[acg]taccct','agggtaa[cgt]|[acg]ttaccct'];
let out=''; for(const p of patterns) out+=p+' '+(bases.match(new RegExp(p,'g'))||[]).length+'\n';
let text=bases; for(const [p,r] of [['tHa[Nt]','<4>'],['aND|caN|Ha[DS]|WaS','<3>'],['a[NSt]|BY','<2>'],['<[^>]*>','|'],['\\|[^|][^|]*\\|','-']]) text=text.replace(new RegExp(p,'g'),r);
fs.writeSync(1,out+'\n'+raw.length+'\n'+bases.length+'\n'+text.length+'\n');
