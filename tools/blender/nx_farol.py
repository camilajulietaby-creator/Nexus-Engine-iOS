import bpy, bmesh, os, math
from mathutils import Matrix

NOMBRE = "farol_calle"
CARPETAS = ["/storage/emulated/0/Download", os.path.expanduser("~"), bpy.app.tempdir]
# material: (color, metalico, rugosidad, emision)
MATS = {
    "metal": ((0.10, 0.11, 0.12), 0.7, 0.45, None),
    "luz": ((0.9, 0.85, 0.7), 0.0, 0.3, (1.0, 0.78, 0.45)),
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
poste("metal", 0, 0, 0.15, 0.30, 0.30)          # base
poste("metal", 0, 0, 3.0, 0.12, 6.0)            # poste
poste("metal", 0, 0, 0.45, 0.20, 0.30)          # collar
caja("metal", 0.85, 0, 6.0, 1.7, 0.08, 0.08)    # brazo
caja("metal", 0.45, 0, 5.72, 0.9, 0.05, 0.05, rotY(-18))   # tirante
caja("metal", 1.55, 0, 5.93, 1.0, 0.36, 0.12)   # carcasa de la lampara
caja("luz", 1.55, 0, 5.865, 0.86, 0.28, 0.03)   # vidrio luminoso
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
