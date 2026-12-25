"""Generate private ARM build inputs. No disc or generated code is distributed."""
from pathlib import Path
import hashlib, shutil, subprocess as sp, sys, tempfile
root=Path(__file__).resolve().parents[1]
def generate(disc, dol, syms, profile):
    parent=root/'private'
    parent.mkdir(exist_ok=True)
    out=parent/disc
    with tempfile.TemporaryDirectory(dir=parent) as temp:
        gen=Path(temp)/'gen'
        sp.run([sys.executable,root/'third_party/gcn-recomp/recomp/recomp.py',dol,syms,gen,profile],check=True)
        (gen/'sha1').write_text(hashlib.sha1(dol.read_bytes()).hexdigest())
        if out.exists(): raise SystemExit(f'Move the old {out} outside private/ and retry.')
        gen.rename(out)
    print('Prepared',disc)
if __name__=='__main__':
    if len(sys.argv)!=2: raise SystemExit('python3 tools/prepare.py image.iso|image.rvz')
    src=Path(sys.argv[1]).resolve(strict=True)
    host=root/'build/reader'
    sp.run(['cmake','-S',root/'app/src/main/cpp','-B',host,'-G','Ninja'],check=True)
    sp.run(['cmake','--build',host],check=True)
    with tempfile.TemporaryDirectory() as tmp:
        path=Path(tmp)
        dol=path/'main.dol'
        disc=sp.check_output([host/'disc-tool',src,dol],text=True).split()[0]
        profile=root/'profiles'/disc
        if not (profile/'sha1').exists(): raise SystemExit(f'No validated steering tables for {disc}')
        sha=hashlib.sha1(dol.read_bytes()).hexdigest()
        if sha!=(profile/'sha1').read_text().strip():raise SystemExit(f'Unsupported {disc} DOL revision {sha}')
        (path/'config.yml').write_text(f'object: "main.dol"\nhash: {sha}\nsymbols: "symbols.txt"\nsplits: "splits.txt"\n')
        if not shutil.which('dtk'): raise SystemExit('Install decomp-toolkit (dtk) on PATH')
        sp.run(['dtk','dol','split','config.yml','out'],cwd=path,check=True)
        generate(disc,dol,path/'symbols.txt',profile)
