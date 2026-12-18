#!/usr/bin/env python3
"""Package the verified ARM artifact; deterministic webOS IPK v2."""
import argparse, io, json, hashlib, tarfile, gzip, pathlib, zipfile
ROOT=pathlib.Path(__file__).resolve().parents[1]
APP='tv.minilauncher.app'; VERSION='1.5.4'
def sha(b): return hashlib.sha256(b).hexdigest()
def tgz(files):
    out=io.BytesIO()
    with gzip.GzipFile(fileobj=out,mode='wb',mtime=0) as g:
        with tarfile.open(fileobj=g,mode='w',format=tarfile.USTAR_FORMAT) as t:
            dirs=set()
            for p in sorted(files):
                parent=pathlib.PurePosixPath(p).parent
                for d in reversed(parent.parents):
                    if str(d)!='.' and str(d) not in dirs:
                        i=tarfile.TarInfo(str(d)+'/');i.type=tarfile.DIRTYPE;i.mode=0o755;t.addfile(i);dirs.add(str(d))
                if str(parent)!='.' and str(parent) not in dirs:
                    i=tarfile.TarInfo(str(parent)+'/');i.type=tarfile.DIRTYPE;i.mode=0o755;t.addfile(i);dirs.add(str(parent))
                data,mode=files[p];i=tarfile.TarInfo(p);i.size=len(data);i.mode=mode;t.addfile(i,io.BytesIO(data))
    return out.getvalue()
def ar(files):
    buf=io.BytesIO();buf.write(b'!<arch>\n')
    for n,b in files:
        buf.write(f'{n+"/":<16}{0:<12}{0:<6}{0:<6}{"100644":<8}{len(b):<10}`\n'.encode());buf.write(b)
        if len(b)%2:buf.write(b'\n')
    return buf.getvalue()
def main():
    p=argparse.ArgumentParser();p.add_argument('build',type=pathlib.Path);a=p.parse_args()
    with zipfile.ZipFile(a.build) as z:
        native=z.read('minilauncher');m=json.loads(z.read('manifest.json'))
    h=hashlib.sha256()
    for n in ('src/main.c','src/gestaltung.h','src/prefs.h','src/stb_image.h','src/stb_truetype.h','src/fotogalerie.h','src/funk.h','src/qrcodegen.c','src/qrcodegen.h','bau.sh'):
        h.update(n.encode()+b'\0'+(ROOT/n).read_bytes()+b'\0')
    assert m=={'app_id':APP,'source_sha256':h.hexdigest(),'binary_sha256':sha(native)}
    assert native[:6]==b'\x7fELF\x01\x01' and native[18:20]==b'\x28\x00'
    prefix='usr/palm/applications/'+APP+'/'
    files={prefix+f.name:(f.read_bytes(),0o644) for f in (ROOT/'app').iterdir() if f.is_file()}
    files[prefix+'minilauncher']=(native,0o755)
    for n in ('LICENSE.md','THIRD_PARTY_NOTICES.md'):
        files[prefix+n]=((ROOT/n).read_bytes(),0o644)
    files['usr/palm/packages/'+APP+'/packageinfo.json']=(json.dumps({'id':APP,'version':VERSION,'app':APP}).encode(),0o644)
    ctl=f'Package: {APP}\nVersion: {VERSION}\nSection: misc\nPriority: optional\nArchitecture: arm\nInstalled-Size: {sum(len(b) for b,_ in files.values())}\nMaintainer: Cordura1945\nDescription: Luna Launcher for webOS\nwebOS-Package-Format-Version: 2\nwebOS-Packager-Version: x.y.x\n'.encode()
    name=f'{APP}_{VERSION}_arm.ipk'; out=ROOT/'downloads';out.mkdir(exist_ok=True)
    b=ar([('debian-binary',b'2.0\n'),('control.tar.gz',tgz({'control':(ctl,0o644)})),('data.tar.gz',tgz(files))])
    (out/name).write_bytes(b);(out/'SHA256SUMS').write_text(sha(b)+'  '+name+'\n')
    (out/'build-manifest.json').write_text(json.dumps(m,indent=2)+'\n')
    print(name,sha(b))
if __name__=='__main__':main()
