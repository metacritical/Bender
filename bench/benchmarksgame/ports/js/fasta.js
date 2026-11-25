// AI-authored single-threaded port of fasta.ben.
import * as fs from 'node:fs';
const n = Number(process.argv[2] || 1000);
const alu = 'GGCCGGGCGCGGTGGCTCACGCCTGTAATCCCAGCACTTTGGGAGGCCGAGGCGGGCGGATCACCTGAGGTCAGGAGTTCGAGACCAGCCTGGCCAACATGGTGAAACCCCGTCTCTACTAAAAATACAAAAATTAGCCGGGCGTGGTGGCGCGCGCCTGTAATCCCAGCTACTCGGGAGGCTGAGGCAGGAGAATCGCTTGAACCCGGGAGGCGGAGGTTGCAGTGAGCCGAGATCGCGCCACTGCACTCCAGCCTGGGCGACAGAGCGAGACTCCGTCTCAAAAA';
let seed = 42, output = '';
function emit(s) { output += s; if (output.length > 65536) { fs.writeSync(1, output); output = ''; } }
function repeat(count) { let pos = 0; while (count > 0) { let line = ''; const size = Math.min(60, count); for (let j=0;j<size;j++) { line += alu[pos]; pos = (pos+1)%alu.length; } emit(line+'\n'); count -= size; } }
function random(probs, chars, count) { let sum=0; const cum=probs.map(p => sum += p); while(count > 0) { let line=''; const size=Math.min(60,count); for(let j=0;j<size;j++) { seed=(seed*3877+29573)%139968; const r=seed/139968; let i=0; while(i<cum.length && !(r<cum[i])) i++; line+=chars[Math.min(i,cum.length-1)]; } emit(line+'\n'); count-=size; } }
emit('>ONE Homo sapiens alu\n'); repeat(2*n);
emit('>TWO IUB ambiguity codes\n'); random([0.27,0.12,0.12,0.27,...Array(11).fill(0.02)],'acgtBDHKMNRSVWY',3*n);
emit('>THREE Homo sapiens frequency\n'); random([0.3029549426680,0.1979883004921,0.1975473066391,0.3015094502008],'acgt',5*n);
if(output) fs.writeSync(1,output);
