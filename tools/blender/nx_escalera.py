import bpy, bmesh, os, math
from mathutils import Matrix

NOMBRE = "escalera_emergencia"
CARPETAS = ["/storage/emulated/0/Download", os.path.expanduser("~"), bpy.app.tempdir]
# material: (color, metalico, rugosidad, emision)
MATS = {
    "acero": ((0.07, 0.08, 0.09), 0.6, 0.55, None),
}

for o in list(bpy.data.objects):
    bpy.data.objects.remove(o, do_unlink=True)
capas = {k: bmesh.new() for k in MATS}

def rotY(g): return Matrix.Rotation(math.radians(g), 4, 'Y')
def rotZ(g): return Matrix.Rotation(math.radians(g), 4, 'Z')

def caja(m, cx, cy, cz, sx, sy, sz, rot=None):
    t = Matrix.Translation((cx, cy, cz))
    if rot is not None:
        t = t @ rot
    t = t @ Matrix.Diagonal((sx, sy, sz, 1.0))
    bmesh.ops.create_cube(capas[m], size=1.0, matrix=t)

def poste(m, cx, cy, cz, d, alto):
    caja(m, cx, cy, cz, d, d, alto)
    caja(m, cx, cy, cz, d, d, alto, rotZ(45))   # dos cajas cruzadas = poste de 8 lados

# ---------- pieza ----------
A = "acero"
ALT = 3.5
PASOS = 18
SUBE = ALT / PASOS
AVANCE = 0.26
ANCHO = 1.0
PY = -0.6
caja(A, 0, PY, ALT - 0.03, 2.0, ANCHO, 0.06)
for x in (-0.95, 0.0, 0.95):
    caja(A, x, PY - ANCHO/2 + 0.03, ALT + 0.52, 0.04, 0.04, 1.04)
caja(A, 0, PY - ANCHO/2 + 0.03, ALT + 1.02, 2.0, 0.05, 0.05)
caja(A, 0, PY - ANCHO/2 + 0.03, ALT + 0.5, 2.0, 0.03, 0.03)
caja(A, -0.97, PY, ALT + 0.52, 0.04, 0.04, 1.04)
caja(A, -0.97, PY, ALT + 1.02, 0.05, ANCHO, 0.05)
for i in range(PASOS):
    x = 1.0 + AVANCE * (i + 0.5)
    z = ALT - SUBE * (i + 1)
    caja(A, x, PY, z - 0.025, AVANCE, ANCHO, 0.05)
ANG = math.degrees(math.atan2(SUBE, AVANCE))
LARGO = (AVANCE**2 + SUBE**2) ** 0.5 * PASOS
cx = 1.0 + AVANCE * PASOS / 2
cz = ALT - SUBE * PASOS / 2 - 0.12
for y in (PY - ANCHO/2 + 0.03, PY + ANCHO/2 - 0.03):
    caja(A, cx, y, cz, LARGO, 0.05, 0.2, rotY(ANG))
y = PY - ANCHO/2 + 0.03
caja(A, cx, y, cz + 1.05, LARGO, 0.05, 0.05, rotY(ANG))
for i in range(0, PASOS, 3):
    x = 1.0 + AVANCE * (i + 0.5)
    z = ALT - SUBE * (i + 1)
    caja(A, x, y, z + 0.52, 0.04, 0.04, 1.04)
for z in (1.0, ALT - 0.3):
    caja(A, 0, -0.15, z, 1.8, 0.3, 0.05)
# ---------- crear objetos y exportar ----------
total = 0
for nombre, bm in capas.items():
    mesh = bpy.data.meshes.new(NOMBRE + "_" + nombre)
    bm.to_mesh(mesh)
    bm.free()
    if len(mesh.vertices) == 0:
        continue
    total += len(mesh.vertices)
    color, metal, rug, emi = MATS[nombre]
    mt = bpy.data.materials.new(nombre)
    mt.use_nodes = True
    b = mt.node_tree.nodes.get("Principled BSDF")
    b.inputs["Base Color"].default_value = (color[0], color[1], color[2], 1)
    b.inputs["Metallic"].default_value = metal
    b.inputs["Roughness"].default_value = rug
    if emi:
        for k in ("Emission Color", "Emission"):
            if k in b.inputs:
                b.inputs[k].default_value = (emi[0], emi[1], emi[2], 1)
                break
        if "Emission Strength" in b.inputs:
            b.inputs["Emission Strength"].default_value = 3.0
    mesh.materials.append(mt)
    obj = bpy.data.objects.new(NOMBRE + "_" + nombre, mesh)
    bpy.context.scene.collection.objects.link(obj)
print("Vertices en total:", total)
if total == 0:
    raise RuntimeError("La malla quedo vacia, no exporto")

for carpeta in CARPETAS:
    try:
        ruta = os.path.join(carpeta, NOMBRE + ".glb")
        bpy.ops.export_scene.gltf(filepath=ruta, export_format='GLB', use_selection=False)
        print("LISTO. Guardado en:", ruta)
        break
    except Exception as e:
        print("No pude guardar en", carpeta, "->", e)
