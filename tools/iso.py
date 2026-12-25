"""Extract an ISO9660 image: iso.py IMAGE OUTDIR"""
import os,struct,sys
f=open(sys.argv[1],'rb'); out=os.path.abspath(sys.argv[2])
def rd(l,n): f.seek(l*2048); return f.read(n)
def walk(l,n,path):
    d=rd(l,n); i=0
    while i<n:
        k=d[i]
        if not k: i=(i//2048+1)*2048; continue
        e,s=struct.unpack_from('<I',d,i+2)[0],struct.unpack_from('<I',d,i+10)[0]; nm=d[i+33:i+33+d[i+32]]
        if nm not in(b'\0',b'\1'):
            nm=nm.decode('ascii').split(';')[0]
            if '/' in nm or '\\' in nm or ':' in nm or nm.startswith('.'): raise SystemExit('bad name '+nm)
            t=os.path.join(path,nm)
            if d[i+25]&2: walk(e,s,t)
            else: os.makedirs(path,exist_ok=True); open(t,'wb').write(rd(e,s))
        i+=k
r=rd(16,2048)[156:190]; walk(struct.unpack_from('<I',r,2)[0],struct.unpack_from('<I',r,10)[0],out)
