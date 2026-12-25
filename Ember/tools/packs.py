"""Build ZIP_STORED stage packs. Optional private replacements are supplied per pack."""
from pathlib import Path
from zipfile import ZipFile,ZIP_STORED
import json,sys,hashlib,re
root=Path(__file__).resolve().parents[1]
recipes=[
    ('Stage_Day_Grid','blue-morning','white-black-grid',True),
    ('Stage_Night_Grid','night','white-black-grid',True),
    ('Stage_GC_YellowSky','yellow-sun','short-light-grass-wind',True)]
def build(dest,source=None):
    dest.mkdir(exist_ok=True,parents=True)
    manifest={'version':1,'stage':'','exclusive':True,'mods':[]}
    for name,sky,floor,clutter in recipes:
        manifest['mods'].append({'pak':name+'.pak','enabled':False})
        data={'version':1,'id':name,'stageSlot':len(manifest['mods']),'target':'fpack/stg/*.fpk','sky':sky,'floor':floor,
              'hide_clutter':clutter,'keep_collision':True,'music':'Wind.trk','source':'movie/ending.h4m'}
        with ZipFile(dest/(name+'.pak'),'w',compression=ZIP_STORED) as z:
            z.writestr('mod.json',json.dumps(data,indent=2))
            if source:
                for f in sorted((source/name).rglob('*')):
                    if not f.is_file(): continue
                    key=f.relative_to(source/name).as_posix()
                    if not re.fullmatch(r'fpack/stg/[a-zA-Z0-9_-]+\.fpk',key) or f.is_symlink():
                        raise ValueError('Non-stage asset: '+key)
                    z.write(f,key)
    (dest/'mod.json').write_text(json.dumps(manifest,indent=2)+'\n')
if __name__=='__main__':
    if len(sys.argv)==1:build(root/'mods')
    elif len(sys.argv)==3:build(Path(sys.argv[2]),Path(sys.argv[1]))
    else:raise SystemExit('packs.py [private-source private-destination]')
