import bpy, bmesh, os, math
from mathutils import Matrix

NOMBRE = "ventana_marco"
CARPETAS = ["/storage/emulated/0/Download", os.path.expanduser("~"), bpy.app.tempdir]
# material: (color, metalico, rugosidad, emision)
MATS = {
    "marco": ((0.16, 0.17, 0.19), 0.7, 0.5, None),
    "vidrio": ((0.03, 0.05, 0.08), 0.6, 0.08, None),
    "piedra": ((0.62, 0.61, 0.58), 0.0, 0.85, None),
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
W, H, G = 1.5, 1.75, 0.06
caja("vidrio", 0, -0.05, H/2, W - 2*G, 0.01, H - 2*G)
caja("marco", 0, -0.05, G/2, W, 0.10, G)
caja("marco", 0, -0.05, H - G/2, W, 0.10, G)
caja("marco", -W/2 + G/2, -0.05, H/2, G, 0.10, H)
caja("marco", W/2 - G/2, -0.05, H/2, G, 0.10, H)
caja("marco", 0, -0.05, H/2, 0.04, 0.10, H - 2*G)
caja("marco", 0, -0.05, H*0.62, W - 2*G, 0.10, 0.04)
caja("piedra", 0, -0.16, -0.04, W + 0.24, 0.32, 0.08)     # alfeizar
caja("piedra", 0, -0.06, H + 0.07, W + 0.20, 0.12, 0.14)  # dintel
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
