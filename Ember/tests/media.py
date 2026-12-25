"""Self-authored PPC addi/blr function, miniature disc, silent video, test tone."""
import tempfile, struct, math, subprocess as sp, hashlib, sys, ctypes
from pathlib import Path
root=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(root/'tools'))
from prepare import generate
def be(*x):return struct.pack('>'+len(x)*'I',*x)
def set32(b,o,*v):b[o:o+4*len(v)]=be(*v)
def build():
    data=bytearray(0x30000)
    data[:6]=b'TEST00'
    set32(data,28,0xc2339f3d)
    set32(data,0x420,0x3000,0x4000,192,192)
    d=bytearray(0x108)
    for off,value in [(0,256),(72,0x80003100),(144,8),(224,0x80003100)]:set32(d,off,value)
    set32(d,256,0x3860002a,0x4e800020)
    data[0x3000:0x3108]=d
    aud=be(3200,0x00400040)+bytes([0x11]*100+[0x99]*100)*16
    payload=be(0x10000,8)+b'FAKEVIDEO'[:8]+be(1,len(aud))+aud
    body=be(0,len(payload),1,1,0x01000000)+payload
    h=bytearray(68);h[:9]=b'HVQM4 1.3'
    set32(h,16,68,len(body),1,1,1)
    set32(h,48,len(aud));set32(h,60,0x02100000,32000)
    film=h+body
    names=bytearray()
    def node(name,off,length,directory=False):
        word=len(names)|(0x01000000 if directory else 0)
        names.extend(name.encode()+bytes(1))
        return be(word,off,length)
    fst=(node('',0,8,True)+node('movie',0,3,True)+node('ending.h4m',0xff00,len(film))
         +node('fpack',0,8,True)+node('stg',3,6,True)+node('demo.fpk',0x17ffe,4)
         +node('chr',3,8,True)+node('fighter.fpk',0x18002,4)+names)
    assert len(fst)<=192
    data[0x17ffc:0x18006]=b'ABORIGCHAR'
    data[0x4000:0x4000+len(fst)]=fst
    data[0xff00:0xff00+len(film)]=film
    return bytes(data),d
def rvz(data,z):
    def compress(x):
        if not z:return x
        dst=ctypes.create_string_buffer(len(x)*2+200)
        length=ctypes.CDLL('libzstd.so.1').ZSTD_compress(dst,len(dst),x,len(x),3)
        assert length>0
        return dst.raw[:length]
    file=bytearray(1024)
    group=b''
    for i in range(0,len(data),32768):
        raw=data[i:i+32768];packed=0
        if i==32768:
            raw=be(0x80000000|4096)+bytes(68)+be(len(raw)-4096)+raw[4096:];packed=len(raw)
        src=compress(raw) if any(raw) else b''
        group+=be(len(file)//4,len(src)|(int(z)<<31),packed)
        file+=src+bytes(-len(src)%4)
    r=compress(struct.pack('>QQII',128,len(data)-128,0,6))
    g=compress(group);file[512:512+len(r)]=r;file[768:768+len(g)]=g
    d=bytearray(220);set32(d,0,1,5 if z else 0,3,32768);d[16:144]=data[:128]
    d[160:180]=hashlib.sha1(b'').digest()
    set32(d,180,1,0,512,len(r),6,0,768,len(g))
    set32(file,0,0x52565a01,0x01000000,0x00030000,220)
    file[16:36]=hashlib.sha1(d).digest();file[36:52]=struct.pack('>QQ',len(data),len(file))
    file[52:72]=hashlib.sha1(file[:52]).digest();file[72:292]=d
    return file
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp);data,dol=build();ref=None
    for name,img in [('iso',data),('none',rvz(data,False)),('zstd',rvz(data,True))]:
        f=p/name;f.write_bytes(img)
        sp.run([sys.argv[1],f,p/'main.dol',p/'test.trk'],check=True)
        assert (p/'main.dol').read_bytes()==dol
        trk=(p/'test.trk').read_bytes()
        assert len(trk)==math.ceil(4799/28)*32 and any(trk) and b'FAKE' not in trk
        assert all(trk[i:i+2]==trk[i+2:i+4] for i in range(0,len(trk),32))
        if ref is not None:assert trk==ref
        ref=trk
        if '--overlay' in sys.argv:
            import json
            from packs import build as packs
            folder=p/'input'/'Stage_Day_Grid'/'fpack'/'stg'
            folder.mkdir(parents=True,exist_ok=True)
            (folder/'demo.fpk').write_bytes(b'MOD1')
            packs(p/'mods',p/'input')
            manifest=p/'mods'/'mod.json'
            obj=json.loads(manifest.read_text())
            obj['mods'][0]['enabled']=True
            obj.update(stage='fpack/stg/demo.fpk',stageSlot=1)
            manifest.write_text(json.dumps(obj))
            (p/'mods'/'Wind.trk').write_bytes(trk)
            sp.run([sys.argv[sys.argv.index('--overlay')+1],f,p/'mods'],check=True)
    for image in [data[:128],data[:0x10000],img[:-16],bytes(len(data)),data[:0xff00]+bytes(68)+data[0xff44:]]:
        f.write_bytes(image)
        assert sp.run([sys.argv[1],f,p/'bad.dol',p/'bad.trk'],capture_output=True).returncode==1
    print('PASS: ISO, RVZ None/Zstd, packed sectors, cross-block H4M, identical DTK, 5 negative cases.')
    if '--module' in sys.argv:
        (p/'symbols.txt').write_text('start = .text:0x80003100; // type:function size:0x8\n')
        generate('TEST00',p/'main.dol',p/'symbols.txt',p)
