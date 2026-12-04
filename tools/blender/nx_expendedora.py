import bpy, bmesh, os, math
from mathutils import Matrix

# ===== Nexus: ayudantes (iguales en todos los scripts) =====
CARPETAS = ["/storage/emulated/0/Download", os.path.expanduser("~"), bpy.app.tempdir]
for o in list(bpy.data.objects):
    bpy.data.objects.remove(o, do_unlink=True)
bm = bmesh.new()
MATS = []   # (nombre, color, metalico, rugosidad, emision)

def mat(nombre, color, metal=0.0, rug=0.6, emision=None):
    for i, m in enumerate(MATS):
        if m[0] == nombre:
            return i
    MATS.append((nombre, color, metal, rug, emision))
    return len(MATS) - 1

def _asignar(ret, idx):
    for v in ret["verts"]:
        for f in v.link_faces:
            f.material_index = idx

def caja(cx, cy, cz, sx, sy, sz, m=0, rot=None):
    """caja centrada en (cx,cy,cz) de tamano (sx,sy,sz); rot = matriz de rotacion opcional"""
    mt = Matrix.Translation((cx, cy, cz))
    if rot is not None:
        mt = mt @ rot
    mt = mt @ Matrix.Diagonal((sx, sy, sz, 1.0))
    _asignar(bmesh.ops.create_cube(bm, size=1.0, matrix=mt), m)

def cilindro(cx, cy, cz, radio, alto, m=0, seg=10):
    """cilindro vertical centrado en (cx,cy,cz)"""
    mt = Matrix.Translation((cx, cy, cz))
    try:
        ret = bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=seg, radius1=radio, radius2=radio, depth=alto, matrix=mt)
    except TypeError:
        ret = bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=seg, diameter1=radio, diameter2=radio, depth=alto, matrix=mt)
    _asignar(ret, m)

def rotY(grados): return Matrix.Rotation(math.radians(grados), 4, 'Y')
def rotZ(grados): return Matrix.Rotation(math.radians(grados), 4, 'Z')
def rotX(grados): return Matrix.Rotation(math.radians(grados), 4, 'X')

def exportar(nombre):
    mesh = bpy.data.meshes.new(nombre)
    bm.to_mesh(mesh)
    bm.free()
    print("Vertices:", len(mesh.vertices), " Triangulos aprox:", sum(len(p.vertices) - 2 for p in mesh.polygons))
    if len(mesh.vertices) == 0:
        raise RuntimeError("La malla quedo vacia, no exporto")
    for (n, color, metal, rug, emi) in MATS:
        mt = bpy.data.materials.new(n)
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
    obj = bpy.data.objects.new(nombre, mesh)
    bpy.context.scene.collection.objects.link(obj)
    for carpeta in CARPETAS:
        try:
            ruta = os.path.join(carpeta, nombre + ".glb")
            bpy.ops.export_scene.gltf(filepath=ruta, export_format='GLB', use_selection=False)
            print("LISTO. Guardado en:", ruta)
            return
        except Exception as e:
            print("No pude guardar en", carpeta, "->", e)

# ===== Pieza =====
# MAQUINA EXPENDEDORA (muy tipica de Japon): 0.8 x 0.75 x 1.8 m, frente luminoso hacia -Y. Origen en el suelo, centro.
CUERPO = mat("cuerpo_rojo", (0.55, 0.06, 0.06), 0.3, 0.45)
PANEL = mat("panel_luz", (0.85, 0.9, 0.95), 0.0, 0.3, (0.75, 0.9, 1.0))
NEGRO = mat("negro", (0.03, 0.03, 0.035), 0.4, 0.5)
BOTON = mat("boton", (0.9, 0.85, 0.2), 0.0, 0.4, (1.0, 0.9, 0.3))

caja(0, 0, 0.9, 0.80, 0.75, 1.80, CUERPO)                    # cuerpo
caja(0, -0.381, 1.28, 0.62, 0.02, 0.78, PANEL)               # vitrina luminosa
for fila in range(3):                                          # latas (rectangulos de colores oscuros sobre la vitrina)
    for col in range(5):
        caja(-0.24 + col*0.12, -0.395, 1.55 - fila*0.26, 0.08, 0.02, 0.18, NEGRO)
caja(0, -0.381, 0.28, 0.62, 0.02, 0.22, NEGRO)               # bandeja de salida
caja(0.26, -0.385, 0.78, 0.18, 0.02, 0.36, NEGRO)            # panel de monedas
for k in range(4):
    caja(0.26, -0.40, 0.65 + k*0.07, 0.10, 0.02, 0.03, BOTON) # botones
caja(0, -0.381, 1.76, 0.70, 0.02, 0.07, PANEL)               # cartel superior
exportar("maquina_expendedora")
