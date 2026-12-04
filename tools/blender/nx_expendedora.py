import bpy, bmesh, os, math
from mathutils import Matrix

NOMBRE = "maquina_expendedora"
CARPETAS = ["/storage/emulated/0/Download", os.path.expanduser("~"), bpy.app.tempdir]
# material: (color, metalico, rugosidad, emision)
MATS = {
    "cuerpo": ((0.55, 0.06, 0.06), 0.3, 0.45, None),
    "panel": ((0.85, 0.9, 0.95), 0.0, 0.3, (0.75, 0.9, 1.0)),
    "negro": ((0.03, 0.03, 0.035), 0.4, 0.5, None),
    "boton": ((0.9, 0.85, 0.2), 0.0, 0.4, (1.0, 0.9, 0.3)),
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
caja("cuerpo", 0, 0, 0.9, 0.80, 0.75, 1.80)
caja("panel", 0, -0.381, 1.28, 0.62, 0.02, 0.78)
for fila in range(3):
    for col in range(5):
        caja("negro", -0.24 + col*0.12, -0.395, 1.55 - fila*0.26, 0.08, 0.02, 0.18)
caja("negro", 0, -0.381, 0.28, 0.62, 0.02, 0.22)
caja("negro", 0.26, -0.385, 0.78, 0.18, 0.02, 0.36)
for k in range(4):
    caja("boton", 0.26, -0.40, 0.65 + k*0.07, 0.10, 0.02, 0.03)
caja("panel", 0, -0.381, 1.76, 0.70, 0.02, 0.07)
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
