# Nexus portable shaders (GLSL 450 -> SPIR-V, Vulkan 1.3)

Port of `platform/ios/App/*.metal` for the Vulkan backend (E03). The Metal files stay the source of truth for Metal until parity is demonstrated (D4).
Build: `python3 tools/shaders/build_shaders.py` (writes `build/spv/<function>.spv` and `shaders/manifest.json`), check: `ctest -R shaders`.
`shaders/manifest.json`: function name (the string passed to the RHI) -> `{stage, spv, entry:"main", source, defines, specialization[], bindings[{set,binding,type,name}]}`.
`spv` paths are relative to the build output dir (default `build/`). The `bindings` list is generated from the SPIR-V, so the backend can build its descriptor layouts from it.

## Resource slot mapping (same numbers as engine/render/GpuTypes.h and ShaderCommon.h)
Metal has a separate slot namespace per stage and per resource kind; Vulkan descriptor sets reproduce exactly that, so `binding == Metal slot` everywhere:

| Vulkan set | Contents | RHI call that fills it |
|---|---|---|
| 0 | vertex-stage buffers (compute: all buffers), binding = slot | `setVertexBuffer*`, `setVertexBytes`, `setComputeBuffer`, `setComputeBytes` |
| 1 | fragment-stage buffers, binding = slot | `setFragmentBuffer`, `setFragmentBytes` |
| 2 | fragment sampled textures (`texture2D`/`textureCube`), binding = slot | `setFragmentTexture` |
| 3 | fragment samplers, binding = slot | `setFragmentSampler` |

Slot numbers: buffers kBufFrame=1, kBufInstances=2, kBufMaterials=3, kBufProbes=4, kBufLights=5, kBufShadowViews=6, kBufShadowView=7, kBufBones=9; textures kTexDFG=6 ... kTexRefract=13; samplers kSampMaterial=0, kSampClamp=1, kSampShadow=2 (comparison sampler, `samplerShadow`).
Descriptor TYPE per binding is in the manifest: structs read as arrays (instances, materials, probes, lights, shadow views, bones, debug lines, particle instances, GPU particle state/output) are `storage_buffer` (std430, read-only except compute); single structs (frame uniforms, per-effect params, shadow view matrix, particle params, GpuParams) are `uniform_buffer` (std140). `setXBytes(data,size,slot)` must therefore be backed by a per-frame ring buffer (<= 4096 B, 256-aligned) bound as a UBO or SSBO as the manifest says. A binding the shader does not declare (e.g. the frame uniforms bound for fs_tonemap) is simply ignored.
**Push constants: none are used.** Everything the Metal code passes with set*Bytes goes through the ring buffer; E03 may optionally optimise <=128 B blocks into push constants later, but then the shader would have to change.
All sampled textures are separate `texture2D`/`textureCube` + `sampler` objects (never combined samplers); `fs_*` shadow lookups use `sampler2DShadow(tAtlas, cmp)`. Depth images (SSAO, DoF, SSR, motion blur, fog) are read as ordinary textures (`.r`) with sampler 0: use a NEAREST sampler or confirm the depth format supports linear filtering.
Unused-but-declared bindings: the scene fragment shaders declare all 13 textures; planar/refract/SSAO etc. must be bound to a dummy 1x1 texture when the feature is off (descriptors may not be left unwritten without nullDescriptor).

## Stage interfaces
- Vertex input (VertexLayout::Mesh, stream 0, 56 B): location 0 pos float3 @0, 1 normal float3 @12, 2 uv float2 @24, 3 tangent float4 @32, 4 uv1 float2 @48. MeshSkinned adds stream 8 (24 B): location 5 joints `uvec4` (VK_FORMAT_R16G16B16A16_UINT) @0, location 6 weights float4 @8. VertexLayout::None has no inputs (`gl_VertexIndex`).
- `gl_InstanceIndex` includes `firstInstance` (same as Metal's `[[instance_id]]` as used by the engine): `drawIndexed(..., baseInstance)` must pass it as `firstInstance`.
- Scene varyings: vs_main -> fs_*: locations 0 worldPos, 1 normal, 2 tangent, 3 uv, 4 uv1, 5 viewDepth, 6 flat instance. vs_depth/vs_shadow -> fs_depth_masked/fs_shadow_masked: 0 uv, 1 flat instance. vs_fullscreen/vs_sky -> fs_*: 0 uv. Debug line: 0 colour. Particles: 0 uv, 1 colour.
- Fragment outputs: location 0 colour (RGBA16F HDR or LDR); `*_gb` variants also location 1 (octahedral normal.rg, roughness.b, reflectivity.a). fs_sky writes only location 0 even when a second attachment exists (the pipeline keeps colorWrite[1]=false).
- **Y convention: every shader keeps the Metal conventions** (clip y up, `uv (0,0)` = top-left, `gl_FragCoord.xy` top-left origin, front-face winding as authored for Metal). The Vulkan backend must therefore draw with a NEGATIVE-HEIGHT viewport (`x=0, y=height, w=width, h=-height`, core in Vulkan 1.1) and keep `frontFace` as the Metal path sets it (the flip inverts apparent winding back). Verified for the fullscreen path only (tests/shader_exec_test.cpp). Cube-map face orientation between Metal and Vulkan (fs_sky_capture / fs_prefilter / probe sampling) is UNVERIFIED: if reflections are mirrored, fix it in the backend's cube view / `frontFacingClockwise`, not in the shaders.
- Depth range 0..1 (same as Metal). Shadow bias: `setDepthBias` -> `vkCmdSetDepthBias` (enable `depthBiasEnable` on shadow pipelines).
- Compute `cs_particles`: buffers 0 = GpuParticle[] (48 B), 1 = ParticleInstance[] (48 B), 2 = GpuParams (240 B UBO). Workgroup size = **specialization constant 0** (default 64): set it to `dispatchThreads(..., threadsPerGroup)` and dispatch `ceil(x/threadsPerGroup)` groups; the shader clips the tail (`gid >= capacity`).

## Files
`include/nx_types.glsl` (all shared structs, slot constants, BRDF, light helpers, frame UBO), `nx_sky.glsl`, `nx_fog.glsl`, `nx_post.glsl`, `nx_particle.glsl`; sources `scene.vert/.frag` (variants by -D), `depth_masked.frag`, `fullscreen.vert`, `sky.frag`, `prefilter.frag`, post effects (`ssao`, `ssao_blur`, `bloom`, `dof`, `motion_blur`, `ssr`, `volfog`, `tonemap`, `fxaa`, `present`, `sharpen`), `debug_line.*`, `particle.*`, `particles.comp`. The function -> (file, defines) table is in `tools/shaders/build_shaders.py`.
