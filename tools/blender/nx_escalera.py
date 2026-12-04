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
# ESCALERA DE EMERGENCIA: plataforma a 3.5 m con baranda + escalera que baja hacia +X. Origen en el suelo.
# La pared esta en y=0; la escalera sale hacia -Y (afuera). Medidas en metros.
ACERO = mat("acero_pintado", (0.07, 0.08, 0.09), 0.6, 0.55)
ALT = 3.5            # altura de la plataforma
PASOS = 18
SUBE = ALT / PASOS   # alto de cada escalon
AVANCE = 0.26        # largo de cada escalon
ANCHO = 1.0          # ancho de la escalera
PY = -0.6            # centro de la escalera hacia afuera de la pared

# Plataforma (2.0 x 1.0) con baranda en los 3 lados libres
caja(0, PY, ALT - 0.03, 2.0, ANCHO, 0.06, ACERO)
for x in (-0.95, 0.0, 0.95):
    caja(x, PY - ANCHO/2 + 0.03, ALT + 0.52, 0.04, 0.04, 1.04, ACERO)     # postes del frente
caja(0, PY - ANCHO/2 + 0.03, ALT + 1.02, 2.0, 0.05, 0.05, ACERO)         # pasamanos del frente
caja(0, PY - ANCHO/2 + 0.03, ALT + 0.5, 2.0, 0.03, 0.03, ACERO)          # barra del medio
caja(-0.97, PY, ALT + 0.52, 0.04, 0.04, 1.04, ACERO)                      # poste lateral izq
caja(-0.97, PY, ALT + 1.02, 0.05, ANCHO, 0.05, ACERO)                     # pasamanos lateral izq

# Escalera: baja desde el borde derecho (x = 1.0) hacia +X
for i in range(PASOS):
    x = 1.0 + AVANCE * (i + 0.5)
    z = ALT - SUBE * (i + 1)
    caja(x, PY, z - 0.025, AVANCE, ANCHO, 0.05, ACERO)                    # escalon
ANG = math.degrees(math.atan2(SUBE, AVANCE))
LARGO = (AVANCE**2 + SUBE**2) ** 0.5 * PASOS
cx = 1.0 + AVANCE * PASOS / 2
cz = ALT - SUBE * PASOS / 2 - 0.12
for y in (PY - ANCHO/2 + 0.03, PY + ANCHO/2 - 0.03):                     # dos largueros inclinados
    caja(cx, y, cz, LARGO, 0.05, 0.2, ACERO, rotY(ANG))
for y in (PY - ANCHO/2 + 0.03,):                                          # baranda de la escalera (lado de afuera)
    caja(cx, y, cz + 1.05, LARGO, 0.05, 0.05, ACERO, rotY(ANG))
    for i in range(0, PASOS, 3):
        x = 1.0 + AVANCE * (i + 0.5)
        z = ALT - SUBE * (i + 1)
        caja(x, y, z + 0.52, 0.04, 0.04, 1.04, ACERO)
# Soportes a la pared
for z in (1.0, ALT - 0.3):
    caja(0, -0.15, z, 1.8, 0.3, 0.05, ACERO)
exportar("escalera_emergencia")
