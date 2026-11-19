#!/usr/bin/env python3
"""AI-authored exact Mach-O executor symbol snapshots; not hot-path counts."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import subprocess

p=argparse.ArgumentParser();p.add_argument('binary',type=Path);p.add_argument('out',type=Path);a=p.parse_args()
a.out.mkdir(parents=True,exist_ok=False)
exe=a.binary.resolve();data=exe.read_bytes()
magic,cpu,sub,filetype,ncmds,sizeofcmds,flags,reserved=struct.unpack_from('<8I',data,0)
if magic!=0xfeedfacf:raise RuntimeError('only little-endian64 Mach-O supported')
sections=[];offset=32
for _ in range(ncmds):
    cmd,size=struct.unpack_from('<II',data,offset)
    if cmd==0x19:
        nsects=struct.unpack_from('<I',data,offset+64)[0]
        for i in range(nsects):
            pos=offset+72+80*i
            sect,seg,addr,length,foff,align,reloff,nreloc,sflags,r1,r2,r3=struct.unpack_from('<16s16sQQ8I',data,pos)
            sections.append({'section':sect.split(b'\0')[0].decode(),'segment':seg.split(b'\0')[0].decode(),'address':addr,'size':length,'file_offset':foff})
    offset+=size
nm=subprocess.check_output(['nm','-n',str(exe)],text=True);(a.out/'nm.txt').write_text(nm)
syms=[]
for line in nm.splitlines():
    m=re.match(r'^([0-9a-fA-F]+)\s+([tT])\s+(\S+)$',line)
    if m:syms.append((int(m[1],16),m[3]))
objdump='/Applications/Xcode.app/Contents/Developer/Toolchains/XcodeDefault.xctoolchain/usr/bin/llvm-objdump'
dis=subprocess.check_output([objdump,'-d',str(exe)],text=True);(a.out/'disassembly.txt').write_text(dis)
rows=[]
for i,(addr,name) in enumerate(syms):
    if not re.fullmatch(r'_nx_[0-7]',name):continue
    sec=next(s for s in sections if s['address']<=addr<s['address']+s['size'])
    nextaddr=next((x for x,n in syms[i+1:] if x>addr),sec['address']+sec['size'])
    end=min(nextaddr,sec['address']+sec['size'])
    raw=data[sec['file_offset']+addr-sec['address']:sec['file_offset']+end-sec['address']]
    code=[]
    for line in dis.splitlines():
        m=re.match(r'^\s*([0-9a-f]+):\s+([0-9a-f]{8})\s+(.*)$',line)
        if m and addr<=int(m[1],16)<end:code.append(line)
    if len(code)*4!=len(raw):raise RuntimeError('range includes unparsed padding/data: '+name)
    binfile=a.out/(name+'.bin');binfile.write_bytes(raw);(a.out/(name+'.asm')).write_text('\n'.join(code)+'\n')
    opcodes={}
    for l in code:
        op=re.match(r'^\s*[0-9a-f]+:\s+[0-9a-f]{8}\s+(\S+)',l)[1];opcodes[op]=opcodes.get(op,0)+1
    rows.append({'symbol':name,'address':hex(addr),'end':hex(end),'machine_bytes':len(raw),'static_symbol_instructions':len(code),'sha256':hashlib.sha256(raw).hexdigest(),'opcodes':opcodes,'scope':'all alternative paths in executor symbol; shared runtime callees excluded'})
(a.out/'manifest.json').write_text(json.dumps({'binary':str(exe),'binary_sha256':hashlib.sha256(data).hexdigest(),'functions':rows},indent=2)+'\n')
print(json.dumps(rows,indent=2))
