import hashlib,json,pathlib,zipfile
root=pathlib.Path(".")
files=("src/main.c","src/gestaltung.h","src/prefs.h","src/stb_image.h","src/stb_truetype.h","src/fotogalerie.h","src/funk.h","src/wetter.h","src/companion.h","src/companion_page.h","src/companion.html","src/companion_icon.h","src/remote-icon.png","src/qrcodegen.c","src/qrcodegen.h","bau.sh")
h=hashlib.sha256()
for n in files: h.update(n.encode()+b"\0"+(root/n).read_bytes()+b"\0")
b=(root/"bau/arm/minilauncher").read_bytes()
assert b[:6]==b"\x7fELF\x01\x01" and b[18:20]==b"\x28\x00", "Not ARM32 ELF"
m={"app_id":"tv.minilauncher.app","source_sha256":h.hexdigest(),"binary_sha256":hashlib.sha256(b).hexdigest()}
with zipfile.ZipFile("LG-V52-ARM-Build.zip","w",zipfile.ZIP_DEFLATED) as z:
    z.writestr("minilauncher",b); z.writestr("manifest.json",json.dumps(m,indent=2))
