"""dis.py START [END] : disassemble the relocated SJ.EXE image, naming strings"""
import sys,os; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
from le import load_le; import capstone
img=load_le(os.path.join(os.path.dirname(os.path.abspath(__file__)),'../build/data/SJ.EXE'))
a=int(sys.argv[1],16); e=int(sys.argv[2],16) if len(sys.argv)>2 else a+0x80
md=capstone.Cs(capstone.CS_ARCH_X86,capstone.CS_MODE_32)
while a<e:
    i=next(md.disasm(img.read(a,16),a,1),None)
    if not i: print(hex(a),'??'); a+=1; continue
    n=''
    for s in range(a,a+i.size):
        t=img.fixups.get(s)
        if t and t>=0xb0000:
            try:
                b=bytes(img.read(t,40)).split(b'\0')[0]
                if len(b)>3 and all(32<=c<127 for c in b): n=' ; "%s"'%b.decode()
            except Exception: pass
    print(f'{a:x}  {i.mnemonic} {i.op_str}{n}'); a+=i.size
