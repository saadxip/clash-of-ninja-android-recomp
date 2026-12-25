from pathlib import Path
import json,sys,subprocess,tempfile,zipfile
root=Path(__file__).resolve().parents[1]
base=json.loads((root/'mods/mod.json').read_text())
with tempfile.TemporaryDirectory() as tmp:
    dest=Path(tmp)
    for key in ('0','1','2','3','selected','offstage','invalidstage','wrongslot','no-target','absent','conflict','bad','length','escape','crc'):
        path=dest/key;path.mkdir()
        for i,m in enumerate(base['mods'],1):
            m['enabled']=key==str(i) or key=='conflict' or (not key.isdigit() and i==1)
            meta=zipfile.ZipFile(root/'mods'/m['pak']).read('mod.json')
            with zipfile.ZipFile(path/m['pak'],'w') as z:
                z.writestr('mod.json',meta)
                z.writestr({'bad':'fpack/chr/test.fpk','escape':'fpack/stg/../chr/test.fpk'}.get(key,'fpack/stg/demo.fpk'),
                        b'wrong size' if key=='length' else ('MOD'+str(i)).encode())
            if key=='crc':
                f=path/m['pak'];f.write_bytes(f.read_bytes().replace(b'MOD',b'BAD'))
        spec=dict(base)
        if key.isdigit() and int(key)>0:
            spec.update(stage='fpack/stg/demo.fpk',stageSlot=int(key))
        if key not in ('0','1','2','3','no-target','selected','offstage','absent','invalidstage'):
            spec.update(stage='fpack/stg/demo.fpk',stageSlot=1)
        if key=='wrongslot':spec['stageSlot']=2
        if key=='absent':spec['stage']='fpack/stg/stg01.fpk'
        if key=='selected':spec['stageSlot']=1
        if key in ('selected','offstage','invalidstage'):
            spec['stage']={'selected':'fpack/stg/demo.fpk','offstage':'fpack/stg/stg04.fpk','invalidstage':'fpack/chr/demo.fpk'}[key]
        (path/'mod.json').write_text(json.dumps(spec))
        (path/'Wind.trk').write_bytes(bytes(4)+bytes([int(key) if key.isdigit() else 1])*28)
    for selected in range(1,4):
        path=dest/f'auto{selected}';path.mkdir()
        spec=json.loads((root/'mods/mod.json').read_text());mod=spec['mods'][selected-1];mod['enabled']=True
        meta=zipfile.ZipFile(root/'mods'/mod['pak']).read('mod.json')
        with zipfile.ZipFile(path/mod['pak'],'w') as z:
            z.writestr('mod.json',meta)
            for i in range(1,5):z.writestr(f'fpack/stg/stg0{i}.fpk',b'DATA')
        (path/'mod.json').write_text(json.dumps(spec))
        (path/'Wind.trk').write_bytes(bytes(4)+bytes([1])*28+bytes(4)+bytes([2])*28)
    path=dest/"named";path.mkdir()
    spec=json.loads((root/"mods/mod.json").read_text());mod=spec["mods"][0];mod["enabled"]=True
    spec.update(stage="fpack/stg/0070000.fpk",stageSlot=1,discSlot=7)
    (path/"mod.json").write_text(json.dumps(spec))
    (path/'Wind.trk').write_bytes(bytes(4)+bytes([6])*28)
    (path/'session.trk').write_bytes(bytes(4)+bytes([7])*28)
    data=(root/"mods"/mod["pak"]).read_bytes()
    (path/mod["pak"]).write_bytes(data)
    with zipfile.ZipFile(path/"session.pak","w") as z:
        z.writestr("mod.json",zipfile.ZipFile(root/"mods"/mod["pak"]).read("mod.json"))
        z.writestr(spec["stage"],b"DEMO")
    ini=(root/'mods/patches.ini').read_text()
    (dest/'off.ini').write_text(ini)
    for f in ('30','45','60','65','90','120','bad'):
        (dest/(f+'.ini')).write_text(ini.replace('false','true').replace('fps=30','fps='+f))
    subprocess.run([sys.argv[1],dest,sys.argv[2]],check=True)
