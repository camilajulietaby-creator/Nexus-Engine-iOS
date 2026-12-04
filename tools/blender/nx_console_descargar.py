# Nexus - descarga un pack (zip o glb) desde la consola de Blender.
# Pegar TODO en la consola. Cambiar URL por el link directo del archivo.
exec('''
import os, urllib.request, zipfile, bpy
URL = "PEGAR_AQUI_EL_LINK_DIRECTO"
DEST = "/storage/emulated/0/Download/nexus_packs"
try:
    os.makedirs(DEST, exist_ok=True)
except Exception as e:
    DEST = os.path.join(bpy.app.tempdir, "nexus_packs"); os.makedirs(DEST, exist_ok=True)
nombre = os.path.basename(URL.split("?")[0]) or "pack.zip"
ruta = os.path.join(DEST, nombre)
req = urllib.request.Request(URL, headers={"User-Agent": "Mozilla/5.0"})
with urllib.request.urlopen(req, timeout=120) as r, open(ruta, "wb") as f:
    f.write(r.read())
print("Descargado:", ruta, os.path.getsize(ruta) // 1024, "KB")
if ruta.lower().endswith(".zip"):
    out = os.path.join(DEST, os.path.splitext(nombre)[0]); os.makedirs(out, exist_ok=True)
    with zipfile.ZipFile(ruta) as z: z.extractall(out)
    ruta = out
for raiz, _, archivos in os.walk(ruta if os.path.isdir(ruta) else DEST):
    for a in archivos:
        if a.lower().endswith((".glb", ".gltf", ".fbx")): print(" ->", os.path.join(raiz, a))
print("LISTO. Mandame el .glb que quieras usar.")
''', {})
