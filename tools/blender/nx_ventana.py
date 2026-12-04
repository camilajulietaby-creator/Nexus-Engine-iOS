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
# VENTANA CON MARCO: 1.5 m x 1.75 m. Origen: centro abajo, pared en y=0, sale hacia -Y (afuera).
MARCO = mat("marco_aluminio", (0.16, 0.17, 0.19), 0.7, 0.5)
VIDRIO = mat("vidrio", (0.03, 0.05, 0.08), 0.6, 0.08)
PIEDRA = mat("piedra_clara", (0.62, 0.61, 0.58), 0.0, 0.85)
W, H, G = 1.5, 1.75, 0.06        # ancho, alto, grosor del marco

caja(0, -0.05, H/2, W - 2*G, 0.01, H - 2*G, VIDRIO)             # vidrio, un poco hacia adentro
caja(0, -0.05, G/2, W, 0.10, G, MARCO)                          # marco inferior
caja(0, -0.05, H - G/2, W, 0.10, G, MARCO)                      # marco superior
caja(-W/2 + G/2, -0.05, H/2, G, 0.10, H, MARCO)                 # marco izquierdo
caja(W/2 - G/2, -0.05, H/2, G, 0.10, H, MARCO)                  # marco derecho
caja(0, -0.05, H/2, 0.04, 0.10, H - 2*G, MARCO)                 # travesano vertical central
caja(0, -0.05, H*0.62, W - 2*G, 0.10, 0.04, MARCO)              # travesano horizontal
caja(0, -0.16, -0.04, W + 0.24, 0.32, 0.08, PIEDRA)             # alfeizar que sobresale
caja(0, -0.06, H + 0.07, W + 0.20, 0.12, 0.14, PIEDRA)          # dintel
exportar("ventana_marco")
