cmake_minimum_required(VERSION 3.20)
project(NexusEngine LANGUAGES CXX)
option(NX_BUILD_METAL_TESTS "macOS only: compile the Metal shaders and build the headless GPU test runner" OFF)
set(NX_CXX_STANDARD 17 CACHE STRING "C++ standard: 17 (default) or 20 (evaluation, see docs/project/reports/E02.md)")
set_property(CACHE NX_CXX_STANDARD PROPERTY STRINGS 17 20)
set(CMAKE_CXX_STANDARD ${NX_CXX_STANDARD})
set(CMAKE_CXX_STANDARD_REQUIRED ON)
option(NX_BUILD_TESTS "Build unit tests (host only, not for iOS)" ON)
find_package(Threads REQUIRED)
# The code base uses a dense one-statement-per-line style; GCC's -Wmisleading-indentation flags many of those lines although the control flow is as written.
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  add_compile_options(-Wno-misleading-indentation)
endif()
add_library(nexus_core STATIC
  engine/core/JobSystem.cpp engine/scene/Scene.cpp
  engine/assets/Mesh.cpp engine/assets/ObjLoader.cpp engine/assets/Image.cpp
  engine/assets/Model.cpp engine/assets/GltfImporter.cpp engine/assets/AssetManager.cpp
  engine/render/Renderer.cpp engine/render/SampleScene.cpp engine/render/TextureManager.cpp engine/render/Material.cpp
  engine/render/Shadows.cpp engine/render/Visibility.cpp engine/assets/MeshOptimizer.cpp engine/assets/TextureCodec.cpp engine/core/MemoryBudget.cpp engine/render/PostProcess.cpp engine/render/PerformanceGovernor.cpp engine/core/Profiler.cpp
  engine/core/Json.cpp engine/world/MaterialAsset.cpp engine/world/World.cpp engine/world/SceneFile.cpp
  engine/physics/Shapes.cpp engine/physics/Narrowphase.cpp engine/physics/Gjk.cpp engine/physics/PhysicsWorld.cpp engine/physics/PhysicsSolver.cpp engine/physics/CharacterController.cpp
  engine/physics/ScenePhysics.cpp engine/physics/Gameplay.cpp engine/physics/PhysicsCAPI.cpp
  engine/animation/Skeleton.cpp engine/animation/Pose.cpp engine/animation/AnimationClip.cpp engine/animation/Controller.cpp engine/animation/Animator.cpp
  engine/animation/Skinning.cpp engine/animation/ModelRig.cpp engine/animation/FbxExport.cpp engine/animation/AnimationSystem.cpp engine/scripting/ManagedRuntime.cpp engine/scripting/ScriptSystem.cpp engine/scripting/ScriptHostApi.cpp engine/scripting/ScriptProject.cpp engine/world/Schemas9.cpp engine/world/Schemas93.cpp engine/terrain/Terrain.cpp engine/terrain/TerrainMesh.cpp engine/terrain/TerrainSystem.cpp engine/vegetation/VegetationMesh.cpp engine/vegetation/VegetationSystem.cpp engine/vegetation/VegetationPhysics.cpp engine/water/WaterSystem.cpp engine/water/BuoyancySystem.cpp engine/environment/EnvironmentSystem.cpp engine/environment/WindSway.cpp engine/particles/ParticleSim.cpp engine/particles/GpuParticleSim.cpp engine/particles/ParticleSystem.cpp engine/navigation/NavMesh.cpp engine/navigation/NavSystem.cpp engine/audio/AudioClip.cpp engine/audio/AudioMixer.cpp engine/audio/AudioSystem.cpp engine/modeling/EditMesh.cpp)
target_include_directories(nexus_core PUBLIC engine)
target_include_directories(nexus_core PRIVATE third_party)
target_link_libraries(nexus_core PUBLIC Threads::Threads ${CMAKE_DL_LIBS})
target_compile_options(nexus_core PRIVATE -Wall -Wextra)
# Editor core (Stage 5): headless C++ with no UI code. The runtime/game app does NOT link it (see platform/ios/project.yml targets).
add_library(nexus_editor STATIC editor/Project.cpp editor/Gizmo.cpp editor/Editor.cpp editor/EditorViewport.cpp editor/EditorPanels.cpp editor/EditorPhysics.cpp editor/EditorAnimation.cpp editor/EditorScripting.cpp editor/EditorNavAudio.cpp editor/EditorTerrain.cpp editor/EditorNature.cpp editor/EditorCity.cpp editor/EditorMadero.cpp editor/EditorNexusPark.cpp editor/EditorMaderoMissions.cpp editor/EditorMaderoAmbient.cpp editor/EditorMaderoStory.cpp editor/EditorRoyale.cpp editor/EditorRoyaleDrop.cpp editor/EditorRoyaleZone.cpp editor/EditorRoyaleWeapons.cpp editor/EditorRoyaleCombat.cpp editor/EditorRoyaleGadgets.cpp editor/EditorRoyaleBots.cpp editor/EditorRoyaleBotSkills.cpp editor/EditorRoyaleLoot.cpp editor/EditorRoyaleInventory.cpp editor/EditorRoyaleMap.cpp editor/EditorRoyaleSquad.cpp editor/EditorRoyaleMeta.cpp editor/EditorRoyaleHud.cpp editor/EditorRoyaleFx.cpp editor/EditorHud.cpp editor/EditorCombat.cpp editor/EditorModeler.cpp editor/PlayerRig.cpp)
target_include_directories(nexus_editor PUBLIC engine editor)
target_link_libraries(nexus_editor PUBLIC nexus_core)
target_compile_options(nexus_editor PRIVATE -Wall -Wextra)
# Stage 10: host benchmark harness (CPU only, never run by ctest). Build with -DCMAKE_BUILD_TYPE=Release for meaningful numbers.
add_executable(nexus_bench tools/bench/nexus_bench.cpp)
target_link_libraries(nexus_bench PRIVATE nexus_core)
target_compile_options(nexus_bench PRIVATE -Wall -Wextra)
if(NX_BUILD_TESTS)
  enable_testing()
  foreach(t core_tests render_tests material_tests model_tests lighting_tests world_tests editor_tests physics_tests scene_physics_tests animation_tests animation_system_tests scripting_tests nav_tests audio_tests particle_tests terrain_tests vegetation_tests water_tests environment_tests governor_tests perf_tests visibility_tests lod_tests memory_tests player_tests modeling_tests madero_tests madero_story_tests madero_qa_tests royale_core_tests royale_drop_tests royale_zone_tests royale_weapons_tests royale_combat_tests royale_gadgets_tests royale_bots_tests royale_botskills_tests royale_loot_tests royale_inventory_tests royale_map_tests royale_squad_tests royale_meta_tests royale_hud_tests royale_fx_tests)
    add_executable(${t} tests/${t}.cpp)
    target_link_libraries(${t} nexus_editor)
    target_compile_definitions(${t} PRIVATE NX_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}" NX_TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}/test_tmp")
  endforeach()
  add_library(nx_test_managed SHARED tests/native_managed_lib.cpp engine/core/Json.cpp)
  target_include_directories(nx_test_managed PRIVATE engine tests)
  set_target_properties(nx_test_managed PROPERTIES CXX_VISIBILITY_PRESET hidden)
  target_compile_definitions(scripting_tests PRIVATE NX_TEST_MANAGED_LIB="$<TARGET_FILE:nx_test_managed>")
  add_dependencies(scripting_tests nx_test_managed)
  add_test(NAME core COMMAND core_tests)
  add_test(NAME render COMMAND render_tests)
  add_test(NAME materials COMMAND material_tests)
  add_test(NAME models COMMAND model_tests)
  add_test(NAME lighting COMMAND lighting_tests)
  add_test(NAME world COMMAND world_tests)
  add_test(NAME editor COMMAND editor_tests)
  add_test(NAME physics COMMAND physics_tests)
  add_test(NAME scene_physics COMMAND scene_physics_tests)
  add_test(NAME animation COMMAND animation_tests)
  add_test(NAME animation_system COMMAND animation_system_tests)
  add_test(NAME player COMMAND player_tests)
  add_test(NAME modeling COMMAND modeling_tests)
  add_test(NAME madero COMMAND madero_tests)
  add_test(NAME madero_story COMMAND madero_story_tests)
  add_test(NAME madero_qa COMMAND madero_qa_tests)
  add_test(NAME royale_core COMMAND royale_core_tests)
  add_test(NAME royale_drop COMMAND royale_drop_tests)
  add_test(NAME royale_zone COMMAND royale_zone_tests)
  add_test(NAME royale_weapons COMMAND royale_weapons_tests)
  add_test(NAME royale_combat COMMAND royale_combat_tests)
  add_test(NAME royale_gadgets COMMAND royale_gadgets_tests)
  add_test(NAME royale_bots COMMAND royale_bots_tests)
  add_test(NAME royale_botskills COMMAND royale_botskills_tests)
  add_test(NAME royale_loot COMMAND royale_loot_tests)
  add_test(NAME royale_inventory COMMAND royale_inventory_tests)
  add_test(NAME royale_map COMMAND royale_map_tests)
  add_test(NAME royale_squad COMMAND royale_squad_tests)
  add_test(NAME royale_meta COMMAND royale_meta_tests)
  add_test(NAME royale_hud COMMAND royale_hud_tests)
  add_test(NAME royale_fx COMMAND royale_fx_tests)
  add_test(NAME scripting COMMAND scripting_tests)
  add_test(NAME navigation COMMAND nav_tests)
  add_test(NAME audio COMMAND audio_tests)
  add_test(NAME particles COMMAND particle_tests)
  add_test(NAME terrain COMMAND terrain_tests)
  add_test(NAME vegetation COMMAND vegetation_tests)
  add_test(NAME water COMMAND water_tests)
  add_test(NAME environment COMMAND environment_tests)
  add_test(NAME governor COMMAND governor_tests)
  add_test(NAME perf COMMAND perf_tests)
  add_test(NAME visibility COMMAND visibility_tests)
  add_test(NAME lod COMMAND lod_tests)
  add_test(NAME memory COMMAND memory_tests)
endif()

# ---- macOS: Metal shader library + headless GPU tests (requires Xcode command line tools) ----
if(APPLE AND NX_BUILD_METAL_TESTS)
  enable_language(OBJCXX)
  set(NX_SHADER_DIR ${CMAKE_CURRENT_SOURCE_DIR}/platform/ios/App)
  set(NX_METAL_SOURCES Shaders.metal Sky.metal PostFX.metal Overlay.metal Particles.metal)
  set(NX_AIR_FILES "")
  foreach(src ${NX_METAL_SOURCES})
    get_filename_component(stem ${src} NAME_WE)
    set(air ${CMAKE_CURRENT_BINARY_DIR}/${stem}.air)
    add_custom_command(OUTPUT ${air}
      COMMAND xcrun -sdk macosx metal -std=macos-metal2.4 -Werror -c ${NX_SHADER_DIR}/${src} -I ${NX_SHADER_DIR} -o ${air}
      DEPENDS ${NX_SHADER_DIR}/${src} ${NX_SHADER_DIR}/ShaderCommon.h COMMENT "Compiling Metal shader ${src}")
    list(APPEND NX_AIR_FILES ${air})
  endforeach()
  set(NX_METALLIB ${CMAKE_CURRENT_BINARY_DIR}/nexus_shaders.metallib)
  add_custom_command(OUTPUT ${NX_METALLIB} COMMAND xcrun -sdk macosx metallib ${NX_AIR_FILES} -o ${NX_METALLIB} DEPENDS ${NX_AIR_FILES})
  add_custom_target(nexus_shaders ALL DEPENDS ${NX_METALLIB})
  add_executable(metal_render_tests platform/macos/MetalRenderTests.mm platform/ios/App/MetalDevice.mm)
  add_dependencies(metal_render_tests nexus_shaders)
  target_include_directories(metal_render_tests PRIVATE platform/ios/App engine)
  target_compile_options(metal_render_tests PRIVATE -fobjc-arc)
  target_link_libraries(metal_render_tests nexus_core "-framework Metal" "-framework MetalKit" "-framework Foundation" "-framework QuartzCore")
  enable_testing()
  add_test(NAME metal COMMAND metal_render_tests ${NX_METALLIB} ${CMAKE_CURRENT_SOURCE_DIR}/assets ${CMAKE_CURRENT_BINARY_DIR})
endif()

# ==== agent blocks: append ONLY inside your own block; never edit another block (see docs/project/AGENT_BRIEF.md) ====
#
#
#
# ---- E01 begin ----
enable_testing()
add_test(NAME arch_layers COMMAND python3 ${CMAKE_SOURCE_DIR}/tools/arch/check_layers.py)
# ---- E01 end ----
#
#
#
# ---- E02 begin ----
if(NX_BUILD_TESTS)
  add_executable(core_ext_tests tests/core_ext_tests.cpp engine/core/EventBus.cpp)
  target_link_libraries(core_ext_tests nexus_core)
  target_compile_options(core_ext_tests PRIVATE -Wall -Wextra)
  add_test(NAME core_ext COMMAND core_ext_tests)
endif()
# ---- E02 end ----
#
#
#
# ---- E03 begin ----
find_package(Vulkan QUIET)
if(Vulkan_FOUND)
  option(NX_BUILD_VULKAN "Build the Vulkan 1.3 RHI backend (nexus_rhi_vulkan) and its tests" ON)
else()
  option(NX_BUILD_VULKAN "Build the Vulkan 1.3 RHI backend (nexus_rhi_vulkan) and its tests" OFF)
endif()
if(NX_BUILD_VULKAN AND Vulkan_FOUND)
  add_library(nexus_rhi_vulkan STATIC engine/rhi/vulkan/VulkanDevice.cpp engine/rhi/vulkan/ShaderLibrary.cpp)
  target_include_directories(nexus_rhi_vulkan PUBLIC engine)
  target_link_libraries(nexus_rhi_vulkan PUBLIC Vulkan::Vulkan)
  target_compile_options(nexus_rhi_vulkan PRIVATE -Wall -Wextra -Wno-missing-field-initializers)
  find_program(NX_GLSLANG glslangValidator)
  if(NX_BUILD_TESTS AND NX_GLSLANG)
    set(NX_VK_SHADER_OUT ${CMAKE_CURRENT_BINARY_DIR}/vulkan_shaders)
    file(MAKE_DIRECTORY ${NX_VK_SHADER_OUT})
    set(NX_VK_SPV "")
    foreach(s fullscreen.vert solid.frag tri.vert quadz.vert mesh.vert inst.vert tex.frag shadow.frag mrt.frag fill.comp)
      add_custom_command(OUTPUT ${NX_VK_SHADER_OUT}/${s}.spv COMMAND ${NX_GLSLANG} -V ${CMAKE_CURRENT_SOURCE_DIR}/tests/vulkan_shaders/${s} -o ${NX_VK_SHADER_OUT}/${s}.spv
        DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tests/vulkan_shaders/${s} COMMENT "glslang ${s}")
      list(APPEND NX_VK_SPV ${NX_VK_SHADER_OUT}/${s}.spv)
    endforeach()
    configure_file(tests/vulkan_shaders/manifest.json ${NX_VK_SHADER_OUT}/manifest.json COPYONLY)
    add_custom_target(vulkan_test_shaders DEPENDS ${NX_VK_SPV})
    add_executable(vulkan_tests tests/vulkan_tests.cpp)
    target_link_libraries(vulkan_tests PRIVATE nexus_rhi_vulkan)
    target_compile_definitions(vulkan_tests PRIVATE NX_VK_SHADER_DIR="${NX_VK_SHADER_OUT}")
    add_dependencies(vulkan_tests vulkan_test_shaders)
    add_test(NAME vulkan COMMAND vulkan_tests)
  endif()
endif()
# ---- E03 end ----
#
#
#
# ---- E04 begin ----
# ---- E04 end ----
#
#
#
# ---- E05 begin ----
# Portable shaders: GLSL 450 -> SPIR-V (glslangValidator), spirv-val, shaders/manifest.json (tools/shaders/build_shaders.py). Skipped when the tools are missing.
find_program(NX_GLSLANG glslangValidator)
find_program(NX_SPIRV_VAL spirv-val)
find_package(Python3 COMPONENTS Interpreter)
if(NX_BUILD_TESTS AND NX_GLSLANG AND NX_SPIRV_VAL AND Python3_FOUND)
  add_test(NAME shaders COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/shaders/build_shaders.py --check)
  find_library(NX_VULKAN_LIB vulkan)
  find_path(NX_VULKAN_INC vulkan/vulkan.h)
  if(NX_VULKAN_LIB AND NX_VULKAN_INC)
    add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/spv/fs_tonemap.spv COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/shaders/build_shaders.py --out ${CMAKE_BINARY_DIR}/spv
      DEPENDS ${CMAKE_SOURCE_DIR}/tools/shaders/build_shaders.py COMMENT "compile shaders/glsl to SPIR-V")
    add_custom_target(nx_spv ALL DEPENDS ${CMAKE_BINARY_DIR}/spv/fs_tonemap.spv)
    add_executable(shader_exec_test tests/shader_exec_test.cpp)
    target_link_libraries(shader_exec_test PRIVATE ${NX_VULKAN_LIB})
    target_include_directories(shader_exec_test PRIVATE ${NX_VULKAN_INC})
    add_dependencies(shader_exec_test nx_spv)
    add_test(NAME shader_exec COMMAND shader_exec_test ${CMAKE_BINARY_DIR}/spv)
    set_tests_properties(shader_exec PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT "VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json")
  endif()
endif()
# ---- E05 end ----
#
#
#
# ---- E06 begin ----
# Standalone ECS (engine/ecs is header-only). The test also includes engine/scene to compare against Scene::updateTransforms; bench tools are never run by ctest.
add_library(nx_ecs_deps STATIC engine/core/JobSystem.cpp engine/scene/Scene.cpp)
target_include_directories(nx_ecs_deps PUBLIC engine)
target_link_libraries(nx_ecs_deps PUBLIC Threads::Threads)
add_executable(ecs_bench tools/bench/ecs_bench.cpp)
target_link_libraries(ecs_bench PRIVATE nx_ecs_deps)
add_executable(ecs_storage_probe tools/bench/ecs_storage_probe.cpp)
target_link_libraries(ecs_storage_probe PRIVATE nx_ecs_deps)
if(NX_BUILD_TESTS)
  add_executable(ecs_tests tests/ecs_tests.cpp)
  target_link_libraries(ecs_tests PRIVATE nx_ecs_deps)
  add_test(NAME ecs COMMAND ecs_tests)
endif()
# ---- E06 end ----
#
#
#
# ---- E07 begin ----
add_executable(physics_bench tools/bench/physics_bench.cpp)
target_link_libraries(physics_bench PRIVATE nexus_core)
if(NX_BUILD_TESTS)
  add_executable(physics_regression_tests tests/physics_regression_tests.cpp)
  target_link_libraries(physics_regression_tests nexus_core)
  add_test(NAME physics_regression COMMAND physics_regression_tests)
endif()
# ---- E07 end ----
#
#
#
# ---- E08 begin ----
# ---- E08 end ----
#
#
#
# ---- E09 begin ----
# ---- E09 end ----
#
#
#
# ---- E10 begin ----
add_library(nexus_input STATIC engine/input/InputTypes.cpp engine/input/InputSnapshot.cpp engine/input/InputDevices.cpp engine/input/InputSystem.cpp engine/input/InputBridge.cpp)
target_include_directories(nexus_input PUBLIC engine)
target_link_libraries(nexus_input PUBLIC nexus_core)
target_compile_options(nexus_input PRIVATE -Wall -Wextra)
if(NX_BUILD_TESTS)
  add_executable(input_tests tests/input_tests.cpp)
  target_link_libraries(input_tests nexus_input)
  target_compile_definitions(input_tests PRIVATE NX_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}" NX_TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}/test_tmp")
  add_test(NAME input COMMAND input_tests)
endif()
# ---- E10 end ----
#
#
#
# ---- G01 begin ----
# ---- G01 end ----
#
#
#
# ---- G02 begin ----
# ---- G02 end ----
#
#
#
# ---- G03 begin ----
# ---- G03 end ----
#
#
#
# ---- G04 begin ----
# ---- G04 end ----
#
#
#
# ---- G05 begin ----
# ---- G05 end ----
#
#
#
# ---- G06 begin ----
# ---- G06 end ----
#
#
#
# ---- P01 begin ----
# ---- P01 end ----
#
#
#
# ---- P02 begin ----
# ---- P02 end ----
#
#
#
# ---- Q01 begin ----
# ---- Q01 end ----
#
#
#
# ---- Q02 begin ----
# ---- Q02 end ----
