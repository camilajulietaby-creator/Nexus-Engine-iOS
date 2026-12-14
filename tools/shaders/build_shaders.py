#!/usr/bin/env python3
"""Compile shaders/glsl/* (GLSL 450, Vulkan) to SPIR-V, validate, and write shaders/manifest.json.

  build_shaders.py [--out DIR]   compile into DIR (default <repo>/build/spv) and (re)write shaders/manifest.json
  build_shaders.py --check       compile into a temp dir, spirv-val everything, fail on ANY glslang warning, and fail if shaders/manifest.json is stale (ctest `shaders`)

The table below maps the engine's function names (the strings passed to the RHI as vertexFunction / fragmentFunction / compute function; identical to the Metal
function names in platform/ios/App/*.metal) to a GLSL source, a stage and -D variant defines.
"""
import argparse, json, os, shutil, subprocess, sys, tempfile

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
GLSL = os.path.join(ROOT, "shaders", "glsl")
MANIFEST = os.path.join(ROOT, "shaders", "manifest.json")

# function -> (source file, defines)
SHADERS = {
  "vs_main": ("scene.vert", ["NX_MAIN"]), "vs_main_skinned": ("scene.vert", ["NX_MAIN", "NX_SKINNED"]),
  "vs_depth": ("scene.vert", ["NX_DEPTH"]), "vs_depth_skinned": ("scene.vert", ["NX_DEPTH", "NX_SKINNED"]),
  "vs_shadow": ("scene.vert", ["NX_SHADOW"]), "vs_shadow_skinned": ("scene.vert", ["NX_SHADOW", "NX_SKINNED"]),
  "fs_opaque": ("scene.frag", ["NX_OPAQUE"]), "fs_masked": ("scene.frag", ["NX_MASKED"]),
  "fs_opaque_gb": ("scene.frag", ["NX_OPAQUE", "NX_GB"]), "fs_masked_gb": ("scene.frag", ["NX_MASKED", "NX_GB"]),
  "fs_translucent": ("scene.frag", ["NX_TRANSLUCENT"]),
  "fs_depth_masked": ("depth_masked.frag", []), "fs_shadow_masked": ("depth_masked.frag", []),
  "vs_fullscreen": ("fullscreen.vert", []), "vs_sky": ("fullscreen.vert", ["NX_SKY"]),
  "fs_sky": ("sky.frag", []), "fs_sky_capture": ("sky.frag", ["NX_CAPTURE"]), "fs_prefilter": ("prefilter.frag", []),
  "fs_ssao": ("ssao.frag", []), "fs_ssao_blur": ("ssao_blur.frag", []),
  "fs_bloom_prefilter": ("bloom.frag", ["NX_PREFILTER"]), "fs_bloom_down": ("bloom.frag", ["NX_DOWN"]), "fs_bloom_up": ("bloom.frag", ["NX_UP"]),
  "fs_dof": ("dof.frag", []), "fs_motion_blur": ("motion_blur.frag", []), "fs_ssr": ("ssr.frag", []), "fs_volfog": ("volfog.frag", []),
  "fs_tonemap": ("tonemap.frag", []), "fs_fxaa": ("fxaa.frag", []), "fs_present": ("present.frag", []), "fs_sharpen": ("sharpen.frag", []),
  "vs_debug_line": ("debug_line.vert", []), "fs_debug_line": ("debug_line.frag", []),
  "vs_particle": ("particle.vert", []), "fs_particle": ("particle.frag", []),
  "cs_particles": ("particles.comp", []),
}
STAGES = {".vert": "vertex", ".frag": "fragment", ".comp": "compute"}
SPEC_DEFAULTS = {"cs_particles": [{"id": 0, "name": "local_size_x", "type": "uint", "default": 64, "meaning": "workgroup size = dispatchThreads threadsPerGroup"}]}

def run(cmd):
    r = subprocess.run(cmd, capture_output=True, text=True)
    return r.returncode, (r.stdout + r.stderr)

def reflect(spv):
    """Descriptor bindings from the SPIR-V disassembly (spirv-dis): [{set, binding, type, name}] sorted."""
    rc, out = run(["spirv-dis", "--raw-id", spv])
    if rc != 0:
        return None, out
    names, dset, bind, vtype, tdef = {}, {}, {}, {}, {}
    for ln in out.splitlines():
        t = ln.split()
        if len(t) >= 3 and t[0] == "OpName":
            names[t[1]] = t[2].strip('"')
        elif len(t) >= 4 and t[0] == "OpDecorate" and t[2] == "DescriptorSet":
            dset[t[1]] = int(t[3])
        elif len(t) >= 4 and t[0] == "OpDecorate" and t[2] == "Binding":
            bind[t[1]] = int(t[3])
        elif len(t) >= 4 and t[0] == "OpDecorate" and t[2] in ("Block", "BufferBlock"):
            tdef[t[1]] = t[2]
        elif len(t) >= 3 and t[1] == "=" and t[2] in ("OpTypeImage", "OpTypeSampler", "OpTypeSampledImage"):
            tdef[t[0]] = t[2]
        elif len(t) >= 5 and t[1] == "=" and t[2] == "OpTypePointer":
            tdef[t[0]] = ("ptr", t[3], t[4])
        elif len(t) >= 5 and t[1] == "=" and t[2] == "OpVariable":
            vtype[t[0]] = (t[3], t[4])
    res = []
    for v, (ptr, sc) in vtype.items():
        if v not in bind:
            continue
        base = tdef.get(ptr, ("ptr", "", ""))[2]
        kind = tdef.get(base, "")
        if sc == "StorageBuffer" or kind == "BufferBlock":
            ty = "storage_buffer"
        elif sc == "Uniform":
            ty = "uniform_buffer"
        elif kind == "OpTypeSampler":
            ty = "sampler"
        else:
            ty = "sampled_image"
        res.append({"set": dset.get(v, 0), "binding": bind[v], "type": ty, "name": names.get(v, v)})
    res.sort(key=lambda b: (b["set"], b["binding"]))
    return res, ""

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "spv"))
    ap.add_argument("--check", action="store_true")
    a = ap.parse_args()
    for tool in ("glslangValidator", "spirv-val", "spirv-cross"):
        if shutil.which(tool) is None:
            print("missing tool: " + tool); return 2
    out = tempfile.mkdtemp(prefix="nxspv_") if a.check else a.out
    os.makedirs(out, exist_ok=True)
    manifest, fails = {}, []
    for fn, (src, defs) in sorted(SHADERS.items()):
        ext = os.path.splitext(src)[1]
        spv = os.path.join(out, fn + ".spv")
        cmd = ["glslangValidator", "-V", "--target-env", "vulkan1.3", "-I" + os.path.join(GLSL, "include"), "-e", "main", "-o", spv]
        cmd += ["-D" + d for d in defs] + [os.path.join(GLSL, src)]
        rc, log = run(cmd)
        text = log.replace(os.path.join(GLSL, src), "").strip()
        if rc != 0 or "WARNING" in log.upper().replace("WARNINGS", ""):
            fails.append("%s (%s): glslang %s\n%s" % (fn, src, "failed" if rc else "warning-as-error", log)); continue
        rc, log = run(["spirv-val", "--target-env", "vulkan1.3", spv])
        if rc != 0:
            fails.append("%s: spirv-val failed\n%s" % (fn, log)); continue
        b, err = reflect(spv)
        if b is None:
            fails.append("%s: spirv-cross reflect failed\n%s" % (fn, err)); continue
        manifest[fn] = {"stage": STAGES[ext], "spv": "spv/" + fn + ".spv", "entry": "main", "source": "shaders/glsl/" + src, "defines": defs,
                        "specialization": SPEC_DEFAULTS.get(fn, []), "bindings": b}
    if fails:
        print("\n".join(fails)); print("FAILED: %d of %d shaders" % (len(fails), len(SHADERS))); return 1
    doc = json.dumps({"version": 1, "target": "vulkan1.3", "note": "spv paths are relative to the build output directory (default build/); bindings: set 0 vertex/compute buffers, set 1 fragment buffers, set 2 textures, set 3 samplers (shaders/glsl/README.md)", "functions": manifest}, indent=1, sort_keys=True) + "\n"
    if a.check:
        shutil.rmtree(out, ignore_errors=True)
        cur = open(MANIFEST).read() if os.path.exists(MANIFEST) else ""
        if cur != doc:
            print("shaders/manifest.json is stale: run python3 tools/shaders/build_shaders.py"); return 1
        print("OK: %d shaders compiled, validated (spirv-val vulkan1.3), no warnings, manifest up to date" % len(manifest)); return 0
    open(MANIFEST, "w").write(doc)
    print("OK: %d shaders -> %s ; wrote %s" % (len(manifest), out, MANIFEST)); return 0

if __name__ == "__main__":
    sys.exit(main())
