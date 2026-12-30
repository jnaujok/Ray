# Regression tests: every readable sample scene is rendered and compared with
# a reference render (some again with anti-aliasing or other color models); the TCP engines must produce exactly what the threads
# do, and scene files must survive a load and save.

add_executable(compare_images compare_images.cpp)

# The scene library's own tests link scene_core alone, without Ray's render
# driver: one of its files that used the driver would leave them unlinked.
add_executable(format_test format_test.cpp)
target_link_libraries(format_test PRIVATE scene_core)

# The shared host/device code and the scene snapshot (2026-alpha-0.38.1),
# built with the host compiler: no GPU needed.
add_executable(shared_test shared_test.cpp)
target_link_libraries(shared_test PRIVATE scene_core)

# The render driver: the wire, the farm, tasks, and the device choice.
add_executable(driver_test driver_test.cpp)
target_link_libraries(driver_test PRIVATE ray_core)

# RayCore, the core as a shared library, through its C interface only.
if(RAY_BUILD_LIBRARY)
    add_executable(raycore_test raycore_test.cpp)
    target_link_libraries(raycore_test PRIVATE RayCore)
    if(WIN32)
        add_custom_command(TARGET raycore_test POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:RayCore> $<TARGET_FILE_DIR:raycore_test>)
        if(RAY_OIDN)
            # Open Image Denoise's DLLs, for every test program here.
            add_custom_command(TARGET raycore_test POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different ${RAY_OIDN_RUNTIME} $<TARGET_FILE_DIR:raycore_test>)
        endif()
    endif()
endif()

# The scene editor's logic, without a display.
add_executable(editor_test editor_test.cpp)
target_link_libraries(editor_test PRIVATE ray_editor_logic ray_core)

set(REFERENCE_DIR "${CMAKE_CURRENT_BINARY_DIR}/reference")
file(ARCHIVE_EXTRACT INPUT "${CMAKE_CURRENT_SOURCE_DIR}/reference/renders.tar.gz"
                     DESTINATION "${REFERENCE_DIR}")
set(RENDER_DIR "${CMAKE_CURRENT_BINARY_DIR}/renders")
file(MAKE_DIRECTORY "${RENDER_DIR}")

set(RAY_TEST_SCENES
    axis_test huh inside_sphere mat_test reflect_me reflect_test2 reflect_test3
    reflection_test scan_test ser_test ser_test2 spec_test test triangle triangle2 xxx)

# The scenes also rendered by networked engines.
set(RAY_NETWORK_SCENES scan_test triangle reflect_test3 xxx)

# The scenes also rendered with corner anti-aliasing (--aa corners), and the
# ones of those also rendered by networked engines.
set(RAY_AA_SCENES scan_test axis_test triangle xxx)
set(RAY_AA_NETWORK_SCENES scan_test xxx)

# The other samplers, rendered with scan_test: name, then the --aa value.
set(RAY_SAMPLER_TESTS
    box       box
    random2   random:samples=2
    random4   random:samples=4
    random9   random:samples=9
    adaptive  adaptive)
set(RAY_SAMPLER_SCENE scan_test)

# The color models other than the default, each rendered with one scene.
set(RAY_COLOR_MODELS gamma srgb reinhard hdr)
set(RAY_COLOR_SCENE scan_test)

add_test(NAME ray_stream_format COMMAND format_test)
# Hair and fur: the scattering model against a white furnace and its own sampling, grooms, and
# moving fur against what an elastic rod does. Not in GitHub's smoke set.
add_test(NAME hair_checks COMMAND format_test --hair)
add_test(NAME shared_code COMMAND shared_test ${PROJECT_SOURCE_DIR}/scenes)
add_test(NAME wire_and_tasks COMMAND driver_test ${PROJECT_SOURCE_DIR}/scenes)

# The GPU backend (RAY_CUDA): cornell_path on the GPU against the CPU, within
# its tolerances (tools/gpu_check.py, tests/reference/gpu_tolerances.json).
# Skipped where there is no GPU (CI).
if(RAY_CUDA)
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_FOUND)
        add_test(NAME gpu_cornell_path
                 COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/gpu_check.py --cpu $<TARGET_FILE:raythrower>
                         --gpu $<TARGET_FILE:raythrower> --only cornell_path --skip-without-gpu
                 WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
        set_tests_properties(gpu_cornell_path PROPERTIES LABELS gpu SKIP_RETURN_CODE 77)
    endif()
endif()

# Windows headers make min and max macros; this catches calls that would break
# the Windows build, on every platform.
add_test(NAME lint_minmax
         COMMAND ${CMAKE_COMMAND} -DROOT=${PROJECT_SOURCE_DIR} -P ${CMAKE_CURRENT_SOURCE_DIR}/LintMinMax.cmake)

# scene_core's files, and the headers they use, include nothing of ray_render's.
add_test(NAME lint_core_line
         COMMAND ${CMAKE_COMMAND} -DROOT=${PROJECT_SOURCE_DIR} "-DSOURCES=${SCENE_CORE_SOURCES}"
                 "-DDRIVER=${RAY_RENDER_HEADERS}" -P ${CMAKE_CURRENT_SOURCE_DIR}/LintCoreLine.cmake)

foreach(scene IN LISTS RAY_TEST_SCENES)
    set(scene_file "${PROJECT_SOURCE_DIR}/scenes/${scene}.ray")

    add_test(NAME render_${scene}
             COMMAND ${CMAKE_COMMAND}
                     -DRAYTHROWER=$<TARGET_FILE:raythrower>
                     -DCOMPARE=$<TARGET_FILE:compare_images>
                     -DSCENE=${scene_file}
                     -DOUTPUT=${RENDER_DIR}/${scene}.raw
                     -DREFERENCE=${REFERENCE_DIR}/${scene}.raw
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
    set_tests_properties(render_${scene} PROPERTIES FIXTURES_SETUP render_${scene} TIMEOUT 300)

    add_test(NAME roundtrip_${scene} COMMAND format_test ${scene_file} ${RENDER_DIR})
endforeach()

list(LENGTH RAY_SAMPLER_TESTS count)
math(EXPR last "${count} - 1")
foreach(index RANGE 0 ${last} 2)
    math(EXPR value_index "${index} + 1")
    list(GET RAY_SAMPLER_TESTS ${index} name)
    list(GET RAY_SAMPLER_TESTS ${value_index} sampler)
    add_test(NAME render_sampler_${name}
             COMMAND ${CMAKE_COMMAND}
                     -DRAYTHROWER=$<TARGET_FILE:raythrower>
                     -DCOMPARE=$<TARGET_FILE:compare_images>
                     -DSCENE=${PROJECT_SOURCE_DIR}/scenes/${RAY_SAMPLER_SCENE}.ray
                     -DOUTPUT=${RENDER_DIR}/${RAY_SAMPLER_SCENE}_${name}.raw
                     -DREFERENCE=${REFERENCE_DIR}/${RAY_SAMPLER_SCENE}_${name}.raw
                     -DAA=${sampler}
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
    set_tests_properties(render_sampler_${name} PROPERTIES FIXTURES_SETUP render_sampler_${name} TIMEOUT 300)
endforeach()

# The Utah teapot: a smooth, double-sided mesh of 6,320 triangles. Rendered
# small, as it was before meshes had a bounding volume hierarchy.
add_test(NAME render_teapot
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/teapot.ray
                 -DOUTPUT=${RENDER_DIR}/teapot.raw
                 -DREFERENCE=${REFERENCE_DIR}/teapot.raw
                 -DSIZE=160x120
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
set_tests_properties(render_teapot PROPERTIES TIMEOUT 600)
# A real lens: scan_test through the double Gauss, focused on the glass
# sphere, with a stratified sampler. Small, since it traces 25 rays a pixel.
add_test(NAME render_lens
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/lens_test.ray
                 -DOUTPUT=${RENDER_DIR}/lens_test.raw
                 -DREFERENCE=${REFERENCE_DIR}/lens_test.raw
                 -DSIZE=160x120
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
set_tests_properties(render_lens PROPERTIES TIMEOUT 600)
add_test(NAME roundtrip_lens_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/lens_test.ray ${RENDER_DIR})
# Chromatic aberration: scan_test through an uncorrected BK7 singlet, each
# sample traced at three single wavelengths (spectral dispersion).
add_test(NAME render_chromatic
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/chromatic_test.ray
                 -DOUTPUT=${RENDER_DIR}/chromatic_test.raw
                 -DREFERENCE=${REFERENCE_DIR}/chromatic_test.raw
                 -DSIZE=160x120
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
set_tests_properties(render_chromatic PROPERTIES FIXTURES_SETUP render_chromatic TIMEOUT 600)
add_test(NAME roundtrip_chromatic_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/chromatic_test.ray ${RENDER_DIR})

# Textures: a checkered floor, an image on a wall and a sphere, and a solid
# checker. The image's pixels must reach networked engines in the scene.
add_test(NAME render_texture
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/texture_test.ray
                 -DOUTPUT=${RENDER_DIR}/texture_test.raw
                 -DREFERENCE=${REFERENCE_DIR}/texture_test.raw
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
set_tests_properties(render_texture PROPERTIES FIXTURES_SETUP render_texture TIMEOUT 300)
add_test(NAME roundtrip_texture_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/texture_test.ray ${RENDER_DIR})
add_test(NAME render_teapot_textured
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/teapot_textured.ray
                 -DOUTPUT=${RENDER_DIR}/teapot_textured.raw
                 -DREFERENCE=${REFERENCE_DIR}/teapot_textured.raw
                 -DSIZE=120x90
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
set_tests_properties(render_teapot_textured PROPERTIES TIMEOUT 600)
add_test(NAME roundtrip_teapot_textured COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/teapot_textured.ray ${RENDER_DIR})
add_test(NAME texture_checks COMMAND format_test --textures ${PROJECT_SOURCE_DIR}/scenes ${RENDER_DIR})
# Engines that come and go: one quits after its first tile, another joins
# during the trace; the image must still be exactly what threads make.
add_test(NAME engine_churn COMMAND driver_test --engines ${PROJECT_SOURCE_DIR}/scenes ${RENDER_DIR})
set_tests_properties(engine_churn PROPERTIES RESOURCE_LOCK ray_network TIMEOUT 120)

# Cylinders, cones and boxes: open and capped, truncated, turned, textured
# and glass.
add_test(NAME render_primitives
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/primitives_test.ray
                 -DOUTPUT=${RENDER_DIR}/primitives_test.raw
                 -DREFERENCE=${REFERENCE_DIR}/primitives_test.raw
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
set_tests_properties(render_primitives PROPERTIES FIXTURES_SETUP render_primitives TIMEOUT 300)
add_test(NAME roundtrip_primitives_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/primitives_test.ray ${RENDER_DIR})

# Solid textures (marble, wood, noise) and glass that absorbs by the
# distance light goes through it.
add_test(NAME render_solid_textures
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/solid_textures_test.ray
                 -DOUTPUT=${RENDER_DIR}/solid_textures_test.raw
                 -DREFERENCE=${REFERENCE_DIR}/solid_textures_test.raw
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
set_tests_properties(render_solid_textures PROPERTIES FIXTURES_SETUP render_solid_textures TIMEOUT 300)
add_test(NAME roundtrip_solid_textures_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/solid_textures_test.ray ${RENDER_DIR})

# Rough (frosted) glass, a brushed mirror, and soft shadows from a
# rectangle light and a sphere light, with a 6x6 stratified sampler.
add_test(NAME render_soft
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/soft_test.ray
                 -DOUTPUT=${RENDER_DIR}/soft_test.raw
                 -DREFERENCE=${REFERENCE_DIR}/soft_test.raw
                 -DSIZE=160x120
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
set_tests_properties(render_soft PROPERTIES FIXTURES_SETUP render_soft TIMEOUT 900)
add_test(NAME roundtrip_soft_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/soft_test.ray ${RENDER_DIR})

# Bump and normal maps, and PNG textures: a brick wall (a PNG color and a
# PNG normal map), hammered copper and orange peel (noise height maps), a
# box embossed by a 16-bit PNG height map, and a wood floor bumped by its
# own grain.
add_test(NAME render_bump
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/bump_test.ray
                 -DOUTPUT=${RENDER_DIR}/bump_test.raw
                 -DREFERENCE=${REFERENCE_DIR}/bump_test.raw
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
set_tests_properties(render_bump PROPERTIES FIXTURES_SETUP render_bump TIMEOUT 300)
add_test(NAME roundtrip_bump_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/bump_test.ray ${RENDER_DIR})

# Spot lights (a hard edge, a soft edge, and a soft-edged disc with soft
# shadows) and a sun with an angular size, whose shadows blur with distance.
add_test(NAME render_lights
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/lights_test.ray
                 -DOUTPUT=${RENDER_DIR}/lights_test.raw
                 -DREFERENCE=${REFERENCE_DIR}/lights_test.raw
                 -DSIZE=160x120
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
set_tests_properties(render_lights PROPERTIES FIXTURES_SETUP render_lights TIMEOUT 300)
add_test(NAME roundtrip_lights_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/lights_test.ray ${RENDER_DIR})

# Light bounced between surfaces: a box with a red wall and a green one,
# whose colors bleed onto the white walls, floor, block and ball, and fill
# light in the shadows and on the ceiling.
add_test(NAME render_bounce
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/bounce_test.ray
                 -DOUTPUT=${RENDER_DIR}/bounce_test.raw
                 -DREFERENCE=${REFERENCE_DIR}/bounce_test.raw
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
set_tests_properties(render_bounce PROPERTIES FIXTURES_SETUP render_bounce TIMEOUT 300)
add_test(NAME roundtrip_bounce_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/bounce_test.ray ${RENDER_DIR})

# The same room with the "hemisphere" method, at the same rays a point (54:
# 9 an object for the 6 objects in reach), for contrast.
add_test(NAME render_bounce_hemisphere
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/bounce_hemisphere_test.ray
                 -DOUTPUT=${RENDER_DIR}/bounce_hemisphere_test.raw
                 -DREFERENCE=${REFERENCE_DIR}/bounce_hemisphere_test.raw
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
set_tests_properties(render_bounce_hemisphere PROPERTIES TIMEOUT 300)
add_test(NAME roundtrip_bounce_hemisphere_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/bounce_hemisphere_test.ray ${RENDER_DIR})

# Haze: an avenue of columns fading into ground mist under a sky.
add_test(NAME render_haze
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/haze_test.ray
                 -DOUTPUT=${RENDER_DIR}/haze_test.raw
                 -DREFERENCE=${REFERENCE_DIR}/haze_test.raw
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
set_tests_properties(render_haze PROPERTIES FIXTURES_SETUP render_haze TIMEOUT 300)
add_test(NAME roundtrip_haze_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/haze_test.ray ${RENDER_DIR})

# Uneven volumes: a bank of cumulus clouds (a noise density, marched) that
# the sun lights and that shades the ground, and a column of smoke lit by two
# spot lights. Rendered small.
add_test(NAME render_clouds
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/clouds_test.ray
                 -DOUTPUT=${RENDER_DIR}/clouds_test.raw
                 -DREFERENCE=${REFERENCE_DIR}/clouds_test.raw
                 -DSIZE=160x90
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
set_tests_properties(render_clouds PROPERTIES TIMEOUT 300)
add_test(NAME roundtrip_clouds_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/clouds_test.ray ${RENDER_DIR})
add_test(NAME render_smoke
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/smoke_test.ray
                 -DOUTPUT=${RENDER_DIR}/smoke_test.raw
                 -DREFERENCE=${REFERENCE_DIR}/smoke_test.raw
                 -DSIZE=160x120
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
set_tests_properties(render_smoke PROPERTIES TIMEOUT 300)
add_test(NAME roundtrip_smoke_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/smoke_test.ray ${RENDER_DIR})

# Caustics (a photon map: a glass ball focusing a lamp into its shadow, a gold
# ring's arc) and subsurface scattering (a ball and a thin pane lit from
# behind). Rendered small.
add_test(NAME render_caustics
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/caustics_test.ray
                 -DOUTPUT=${RENDER_DIR}/caustics_test.raw
                 -DREFERENCE=${REFERENCE_DIR}/caustics_test.raw
                 -DSIZE=160x120
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
set_tests_properties(render_caustics PROPERTIES TIMEOUT 300)
add_test(NAME roundtrip_caustics_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/caustics_test.ray ${RENDER_DIR})
add_test(NAME render_subsurface
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/subsurface_test.ray
                 -DOUTPUT=${RENDER_DIR}/subsurface_test.raw
                 -DREFERENCE=${REFERENCE_DIR}/subsurface_test.raw
                 -DSIZE=160x120
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
set_tests_properties(render_subsurface PROPERTIES TIMEOUT 300)
add_test(NAME roundtrip_subsurface_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/subsurface_test.ray ${RENDER_DIR})

# The Cornell box (Cornell's measured box, its two blocks, lit by its glowing
# ceiling panel with two bounces of indirect light), with a mirror and a glass
# sphere, the glass sphere's caustic from the panel's photons, and the Naujok box
# (closed by a blue wall behind the camera), small and one ray a pixel: they
# bounce light a lot.
# The freely licensed classic test models: Spot the cow in her texture,
# Blender's Suzanne and the Utah teapot (the Stanford scans aren't in the
# repository; tools/fetch_classic_models.sh gets them for classic_scans.ray).
add_test(NAME render_classic
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/classic_test.ray
                 -DOUTPUT=${RENDER_DIR}/classic_test.raw
                 -DREFERENCE=${REFERENCE_DIR}/classic_test.raw
                 -DSIZE=160x90
                 -DAA=stratified:grid=2
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
set_tests_properties(render_classic PROPERTIES TIMEOUT 300)
add_test(NAME roundtrip_classic_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/classic_test.ray ${RENDER_DIR})

foreach(box IN ITEMS cornell_box cornell_spheres cornell_caustic naujok_box cornell_path)
    add_test(NAME render_${box}
             COMMAND ${CMAKE_COMMAND}
                     -DRAYTHROWER=$<TARGET_FILE:raythrower>
                     -DCOMPARE=$<TARGET_FILE:compare_images>
                     -DSCENE=${PROJECT_SOURCE_DIR}/scenes/${box}.ray
                     -DOUTPUT=${RENDER_DIR}/${box}.raw
                     -DREFERENCE=${REFERENCE_DIR}/${box}.raw
                     -DSIZE=64x64
                     -DAA=stratified:grid=1
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
    set_tests_properties(render_${box} PROPERTIES TIMEOUT 300)
    add_test(NAME roundtrip_${box} COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/${box}.ray ${RENDER_DIR})
endforeach()

# Alpha cut-outs: a leaf (an RGBA image's alpha) and a lattice (a gray mask's
# luminance) on flat cards over a checkered floor, lit by a low sun; the cards
# and their shadows are cut out. With Ray's usual integrator and the path one.
foreach(scene IN ITEMS cutout_test cutout_path)
    add_test(NAME render_${scene}
             COMMAND ${CMAKE_COMMAND}
                     -DRAYTHROWER=$<TARGET_FILE:raythrower>
                     -DCOMPARE=$<TARGET_FILE:compare_images>
                     -DSCENE=${PROJECT_SOURCE_DIR}/scenes/${scene}.ray
                     -DOUTPUT=${RENDER_DIR}/${scene}.raw
                     -DREFERENCE=${REFERENCE_DIR}/${scene}.raw
                     -DSIZE=160x120
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
    set_tests_properties(render_${scene} PROPERTIES TIMEOUT 300)
    add_test(NAME roundtrip_${scene} COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/${scene}.ray ${RENDER_DIR})
endforeach()

# Glowing objects: a neon ring and bolt, glowing letters and a lamp's glowing
# ball light a wet street at night, in mist that scatters their light (halos),
# with bloom. Rendered small.
add_test(NAME render_glow
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/glow_test.ray
                 -DOUTPUT=${RENDER_DIR}/glow_test.raw
                 -DREFERENCE=${REFERENCE_DIR}/glow_test.raw
                 -DSIZE=160x120
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
set_tests_properties(render_glow PROPERTIES FIXTURES_SETUP render_glow TIMEOUT 300)
add_test(NAME roundtrip_glow_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/glow_test.ray ${RENDER_DIR})

# The material presets: thirty spheres, one of each finish in the library.
add_test(NAME render_materials
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/materials_test.ray
                 -DOUTPUT=${RENDER_DIR}/materials_test.raw
                 -DREFERENCE=${REFERENCE_DIR}/materials_test.raw
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
set_tests_properties(render_materials PROPERTIES FIXTURES_SETUP render_materials TIMEOUT 300)
add_test(NAME roundtrip_materials_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/materials_test.ray ${RENDER_DIR})

# Beam profiles on a wall, a slide projected from a spot, an attenuated light.
add_test(NAME render_projector
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/projector_test.ray
                 -DOUTPUT=${RENDER_DIR}/projector_test.raw
                 -DREFERENCE=${REFERENCE_DIR}/projector_test.raw
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
set_tests_properties(render_projector PROPERTIES FIXTURES_SETUP render_projector TIMEOUT 300)
add_test(NAME roundtrip_projector_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/projector_test.ray ${RENDER_DIR})

# Underwater: blue-green haze, sand, and caustics projected from the sun.
add_test(NAME render_underwater
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/underwater_test.ray
                 -DOUTPUT=${RENDER_DIR}/underwater_test.raw
                 -DREFERENCE=${REFERENCE_DIR}/underwater_test.raw
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
set_tests_properties(render_underwater PROPERTIES FIXTURES_SETUP render_underwater TIMEOUT 300)
add_test(NAME roundtrip_underwater_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/underwater_test.ray ${RENDER_DIR})

# Texture maps: frosting, polish, index and see-through patches from
# textures, bumps of varying depth, and a light colored by a 3D texture.
add_test(NAME render_maps
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/maps_test.ray
                 -DOUTPUT=${RENDER_DIR}/maps_test.raw
                 -DREFERENCE=${REFERENCE_DIR}/maps_test.raw
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
set_tests_properties(render_maps PROPERTIES FIXTURES_SETUP render_maps TIMEOUT 300)
add_test(NAME roundtrip_maps_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/maps_test.ray ${RENDER_DIR})

# Weighted light sampling over a layered coat and sheen, with textures
# filtered and the image denoised: the GPU's check scene for them
# (tools/gpu_check.py); its CPU image is the torture test's parts.
add_test(NAME roundtrip_picks_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/picks_test.ray ${RENDER_DIR})

# Textures inside glass: art glass swirls, smoky quartz, amber with dark
# flecks, and veins floating in a clear block.
add_test(NAME render_volume
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/volume_test.ray
                 -DOUTPUT=${RENDER_DIR}/volume_test.raw
                 -DREFERENCE=${REFERENCE_DIR}/volume_test.raw
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
set_tests_properties(render_volume PROPERTIES FIXTURES_SETUP render_volume TIMEOUT 300)
add_test(NAME roundtrip_volume_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/volume_test.ray ${RENDER_DIR})

# The shapes of 0.16: a torus, a disc and an annulus, an open paraboloid, a
# capped hyperboloid, a rounded and a pinched superquadric, and a rounded box.
add_test(NAME render_shapes
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/shapes_test.ray
                 -DOUTPUT=${RENDER_DIR}/shapes_test.raw
                 -DREFERENCE=${REFERENCE_DIR}/shapes_test.raw
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
set_tests_properties(render_shapes PROPERTIES FIXTURES_SETUP render_shapes TIMEOUT 300)
add_test(NAME roundtrip_shapes_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/shapes_test.ray ${RENDER_DIR})

# Text from a TrueType font: beveled gold letters, two lines set centered,
# and a word carved out of a rounded slab with a csg.
add_test(NAME render_text
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/text_test.ray
                 -DOUTPUT=${RENDER_DIR}/text_test.raw
                 -DREFERENCE=${REFERENCE_DIR}/text_test.raw
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
set_tests_properties(render_text PROPERTIES FIXTURES_SETUP render_text TIMEOUT 300)
add_test(NAME roundtrip_text_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/text_test.ray ${RENDER_DIR})

# Bezier patches: the Utah teapot as its 32 patches beside the mesh teapot.
# NURBS: a rational torus beside the analytic one, and a B-spline sheet with
# a texture and a bump map across it. Lathes: chess pieces, a glass goblet, an
# open vase and a cut-away orange. Extrusions: a tapered star, a twisted
# column, a beveled frame with a hole, and sweeps (a spring, a closed loop and
# a square rail). Hair: seven locks of the hair material, by pigment and by color. Fur: six balls, a part of the groom each. Fur detail: balls further and further off. The monster: long and short fur from painted maps, in a wind. Subdivision: coarse meshes, and the smooth surfaces cut from them. Displacement: a boulder, cobbles, bricks, dents and scales pushed out of plain meshes by textures. Detail: a street and walls cut as finely as they are seen. Relief: brick, bark and rock by their presets.
foreach(scene IN ITEMS patches nurbs curves hair fur fur_detail monster lathe extrusion implicit blob fractal subdivision displacement detail relief)
    add_test(NAME render_${scene}
             COMMAND ${CMAKE_COMMAND}
                     -DRAYTHROWER=$<TARGET_FILE:raythrower>
                     -DCOMPARE=$<TARGET_FILE:compare_images>
                     -DSCENE=${PROJECT_SOURCE_DIR}/scenes/${scene}_test.ray
                     -DOUTPUT=${RENDER_DIR}/${scene}_test.raw
                     -DREFERENCE=${REFERENCE_DIR}/${scene}_test.raw
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
    set_tests_properties(render_${scene} PROPERTIES FIXTURES_SETUP render_${scene} TIMEOUT 300)
    add_test(NAME roundtrip_${scene}_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/${scene}_test.ray ${RENDER_DIR})
endforeach()

# The Apollo cameras: the Hasselblad Electric Camera with its 80 mm Planar,
# Kodak film (its curve, grain and halation), the Data Camera's Reseau
# crosses blooming over by a bright sphere, and Tranquility Base on regolith;
# the Najdorf chessboard through the double Gauss wide open (glTF pieces), and
# NASA frame AS11-40-5903 recreated (glTF astronaut and lunar module, a gold visor),
# and AS11-40-5927: the LM-5 Eagle prefab brought in by an include, its SEQ bay open.
foreach(scene IN ITEMS apollo_lenses film reseau tranquility chess_dof as11_40_5903 as11_40_5927)
    add_test(NAME render_${scene}
             COMMAND ${CMAKE_COMMAND}
                     -DRAYTHROWER=$<TARGET_FILE:raythrower>
                     -DCOMPARE=$<TARGET_FILE:compare_images>
                     -DSCENE=${PROJECT_SOURCE_DIR}/scenes/${scene}_test.ray
                     -DOUTPUT=${RENDER_DIR}/${scene}_test.raw
                     -DREFERENCE=${REFERENCE_DIR}/${scene}_test.raw
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
    set_tests_properties(render_${scene} PROPERTIES FIXTURES_SETUP render_${scene} TIMEOUT 300)
    add_test(NAME roundtrip_${scene}_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/${scene}_test.ray ${RENDER_DIR})
endforeach()

# An environment map: an HDR sky behind the scene, in a mirror ball and
# through a glass one, lighting the diffuse surfaces (image-based lighting).
add_test(NAME render_environment
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/environment_test.ray
                 -DOUTPUT=${RENDER_DIR}/environment_test.raw
                 -DREFERENCE=${REFERENCE_DIR}/environment_test.raw
                 -DSIZE=160x120
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
set_tests_properties(render_environment PROPERTIES FIXTURES_SETUP render_environment TIMEOUT 300)
add_test(NAME roundtrip_environment_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/environment_test.ray ${RENDER_DIR})

# An equirectangular panorama: the whole surroundings in one image, laid out as
# an environment map reads it (+z in the middle, +x a quarter to the right).
add_test(NAME render_panorama
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/panorama_test.ray
                 -DOUTPUT=${RENDER_DIR}/panorama_test.raw
                 -DREFERENCE=${REFERENCE_DIR}/panorama_test.raw
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
set_tests_properties(render_panorama PROPERTIES FIXTURES_SETUP render_panorama TIMEOUT 300)
add_test(NAME roundtrip_panorama_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/panorama_test.ray ${RENDER_DIR})

# Constructive solid geometry: a lens blank (two spheres' intersection), a
# bowl (a shell cut by a turned box, shaded by its parts' materials), a die
# (a rounded cube, itself a csg, with drilled pips painted black) and a
# hammered capsule (a union).
add_test(NAME render_csg
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/csg_test.ray
                 -DOUTPUT=${RENDER_DIR}/csg_test.raw
                 -DREFERENCE=${REFERENCE_DIR}/csg_test.raw
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
set_tests_properties(render_csg PROPERTIES FIXTURES_SETUP render_csg TIMEOUT 300)
add_test(NAME roundtrip_csg_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/csg_test.ray ${RENDER_DIR})

# Dispersion: a flint glass prism (a csg) and ball before white bars, which
# they fan out into a spectrum (spectral dispersion).
add_test(NAME render_prism
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/prism_test.ray
                 -DOUTPUT=${RENDER_DIR}/prism_test.raw
                 -DREFERENCE=${REFERENCE_DIR}/prism_test.raw
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
set_tests_properties(render_prism PROPERTIES FIXTURES_SETUP render_prism TIMEOUT 900 LABELS slow)
add_test(NAME roundtrip_prism_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/prism_test.ray ${RENDER_DIR})

# Model files: a puzzle cube and a gem from colored STL files (the VisCAM and
# Magics conventions) and a ring from an OBJ file with texture coordinates.
add_test(NAME render_models
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/models_test.ray
                 -DOUTPUT=${RENDER_DIR}/models_test.raw
                 -DREFERENCE=${REFERENCE_DIR}/models_test.raw
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
set_tests_properties(render_models PROPERTIES FIXTURES_SETUP render_models TIMEOUT 300)
add_test(NAME roundtrip_models_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/models_test.ray ${RENDER_DIR})

# 3DBenchy (225,706 triangles from its STL file) at its true 60 mm, printed in
# grey plastic: the printed material, 0.2 mm layers up the scene's y. At
# 640x480, not the scene's 1024x768, to keep the reference small.
add_test(NAME render_benchy
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/benchy_test.ray
                 -DOUTPUT=${RENDER_DIR}/benchy_test.raw
                 -DREFERENCE=${REFERENCE_DIR}/benchy_test.raw
                 -DSIZE=640x480
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
set_tests_properties(render_benchy PROPERTIES FIXTURES_SETUP render_benchy TIMEOUT 900 LABELS slow)
add_test(NAME roundtrip_benchy_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/benchy_test.ray ${RENDER_DIR})

# Tests labelled "slow" take minutes (more on a small machine or under the
# sanitizers); `ctest -LE slow` runs the rest, fixtures and all.

# The torture test: every kind of object (the teapot too), reflection,
# refraction and textures, through the double Gauss with a 5x5 stratified
# sampler. Rendered small; the scene itself is 1024x768.
add_test(NAME render_torture
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/torture_test.ray
                 -DOUTPUT=${RENDER_DIR}/torture_test.raw
                 -DREFERENCE=${REFERENCE_DIR}/torture_test.raw
                 -DSIZE=160x120
                 -DSTATS_JSON=${RENDER_DIR}/torture_test_stats.json
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
# Labelled torture as well as slow: CI leaves it out (ctest -LE torture), since the runners are
# too slow for it; the full preset runs it locally before every merge.
set_tests_properties(render_torture PROPERTIES TIMEOUT 900 LABELS "slow;torture" FIXTURES_SETUP render_torture)
# What that render costs: its rays, by kind, against the last release's
# (tests/reference/torture_ray_counts.json); more than 1% more rays in all
# fails. Labelled torture too, so it runs with the render, on pico-dev only.
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    add_test(NAME ray_cost_torture
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/ray_cost.py
                     --stats ${RENDER_DIR}/torture_test_stats.json)
    set_tests_properties(ray_cost_torture PROPERTIES FIXTURES_REQUIRED render_torture LABELS "slow;torture")
endif()
add_test(NAME roundtrip_torture_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/torture_test.ray ${RENDER_DIR})

# The landscape tools on synthetic data (no downloads): tools/cog.py's GeoTIFF reading (LZW, the
# predictors, UTM and geographic placement) and tools/make_tree.py's species. Skipped (77) where
# numpy isn't installed.
if(Python3_Interpreter_FOUND)
    add_test(NAME earth_tools COMMAND ${Python3_EXECUTABLE} -I ${PROJECT_SOURCE_DIR}/tests/earth_tools_test.py)
    set_tests_properties(earth_tools PROPERTIES SKIP_RETURN_CODE 77 LABELS slow TIMEOUT 600)
endif()

add_test(NAME render_sampler_stratified
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/${RAY_SAMPLER_SCENE}.ray
                 -DOUTPUT=${RENDER_DIR}/${RAY_SAMPLER_SCENE}_stratified.raw
                 -DREFERENCE=${REFERENCE_DIR}/${RAY_SAMPLER_SCENE}_stratified.raw
                 -DAA=stratified:grid=3
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)

add_test(NAME roundtrip_teapot COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/teapot.ray ${RENDER_DIR})

foreach(model IN LISTS RAY_COLOR_MODELS)
    add_test(NAME render_color_${model}
             COMMAND ${CMAKE_COMMAND}
                     -DRAYTHROWER=$<TARGET_FILE:raythrower>
                     -DCOMPARE=$<TARGET_FILE:compare_images>
                     -DSCENE=${PROJECT_SOURCE_DIR}/scenes/${RAY_COLOR_SCENE}.ray
                     -DOUTPUT=${RENDER_DIR}/${RAY_COLOR_SCENE}_${model}.raw
                     -DREFERENCE=${REFERENCE_DIR}/${RAY_COLOR_SCENE}_${model}.raw
                     -DCOLOR=${model}
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
endforeach()

foreach(scene IN LISTS RAY_AA_SCENES)
    add_test(NAME render_aa_${scene}
             COMMAND ${CMAKE_COMMAND}
                     -DRAYTHROWER=$<TARGET_FILE:raythrower>
                     -DCOMPARE=$<TARGET_FILE:compare_images>
                     -DSCENE=${PROJECT_SOURCE_DIR}/scenes/${scene}.ray
                     -DOUTPUT=${RENDER_DIR}/${scene}_aa.raw
                     -DREFERENCE=${REFERENCE_DIR}/${scene}_aa.raw
                     -DAA=corners
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
    set_tests_properties(render_aa_${scene} PROPERTIES FIXTURES_SETUP render_aa_${scene} TIMEOUT 300)
endforeach()

# Networked engines must produce exactly what threads do, byte for byte.
# That holds at any size, so each networked test renders its scene small
# (RAY_NETWORK_SIZE, in RAY_NETWORK_TILE tiles, so three engines still share
# many tiles), once with threads and once with engines, and compares the
# two; it needs no other test. Each listens on its own port, outside the
# range the system hands out for outgoing connections, so they can run at
# the same time.
set(RAY_NETWORK_SIZE 96x72)
set(RAY_NETWORK_TILE 16)
set(ray_network_port 27997)

# ray_network_test(<name> <scene file> [AA <sampler>] [LABELS <labels>] [EXR]
#                  [ENGINE_THREADS <n>])
# ENGINE_THREADS has the engines run that many threads each, sharing one copy
# of the scene: seven tasks, as engines of n, n and the rest.
function(ray_network_test name scene)
    cmake_parse_arguments(NET "EXR" "AA;LABELS;ENGINE_THREADS" "" ${ARGN})
    math(EXPR port "${ray_network_port} + 1")
    set(ray_network_port ${port} PARENT_SCOPE)
    set(aa_arg "")
    if(NET_AA)
        set(aa_arg "-DAA=${NET_AA}")
    endif()
    if(NET_EXR)
        list(APPEND aa_arg "-DEXR=ON")
    endif()
    if(NET_ENGINE_THREADS)
        list(APPEND aa_arg "-DENGINE_THREADS=${NET_ENGINE_THREADS}")
    endif()
    add_test(NAME network_${name}
             COMMAND ${CMAKE_COMMAND}
                     -DRAYTHROWER=$<TARGET_FILE:raythrower>
                     -DCOMPARE=$<TARGET_FILE:compare_images>
                     -DSCENE=${scene}
                     -DOUTPUT=${RENDER_DIR}/${name}_network.raw
                     -DMODE=network
                     -DSELF_CHECK=ON
                     -DPORT=${port}
                     -DSIZE=${RAY_NETWORK_SIZE}
                     -DTILE=${RAY_NETWORK_TILE}
                     ${aa_arg}
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
    # A master and three engines.
    set_tests_properties(network_${name} PROPERTIES PROCESSORS 4 TIMEOUT 300)
    if(NET_LABELS)
        set_tests_properties(network_${name} PROPERTIES LABELS ${NET_LABELS})
    endif()
endfunction()

foreach(scene IN LISTS RAY_NETWORK_SCENES)
    ray_network_test(${scene} ${PROJECT_SOURCE_DIR}/scenes/${scene}.ray)
endforeach()
foreach(scene IN LISTS RAY_AA_NETWORK_SCENES)
    ray_network_test(aa_${scene} ${PROJECT_SOURCE_DIR}/scenes/${scene}.ray AA corners)
endforeach()

# The rays a render casts, by kind (raythrower --stats-json), must be the same
# with 4 threads, 2 threads and 3 networked engines. Between them the scenes
# cast every kind: area, spot, sun, sky, glow and haze shadow rays, bounce
# rays, reflections and refractions.
foreach(scene IN ITEMS soft lights environment bounce glow)
    math(EXPR port "${ray_network_port} + 1")
    set(ray_network_port ${port})
    add_test(NAME ray_counts_${scene}
             COMMAND ${CMAKE_COMMAND}
                     -DRAYTHROWER=$<TARGET_FILE:raythrower>
                     -DSCENE=${PROJECT_SOURCE_DIR}/scenes/${scene}_test.ray
                     -DOUTPUT=${RENDER_DIR}
                     -DSIZE=48x36
                     -DPORT=${port}
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/RayCountTest.cmake)
    set_tests_properties(ray_counts_${scene} PROPERTIES PROCESSORS 4 TIMEOUT 300)
endforeach()

# raythrower --fast (1.5.0): about a quarter of the camera rays, and an image close to the full
# render's. Run on four scenes: direct light, bounce light, glowing objects, and six lamps (four
# picked a point, 1.5.1).
foreach(scene cornell_box bounce_test glow_test lamps_test)
    add_test(NAME render_fast_${scene}
             COMMAND ${CMAKE_COMMAND}
                     -DRAYTHROWER=$<TARGET_FILE:raythrower>
                     -DCOMPARE=$<TARGET_FILE:compare_images>
                     -DSCENE=${PROJECT_SOURCE_DIR}/scenes/${scene}.ray
                     -DOUTPUT=${RENDER_DIR}
                     -DSIZE=${RAY_NETWORK_SIZE}
                     -DMEAN=8
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/FastTest.cmake)
    set_tests_properties(render_fast_${scene} PROPERTIES PROCESSORS 4 TIMEOUT 300)
endforeach()

# The random sampler's points must not depend on which task traces a ray, and
# the adaptive sampler decides on rays from colors; engines must decide the same.
ray_network_test(sampler_random4 ${PROJECT_SOURCE_DIR}/scenes/${RAY_SAMPLER_SCENE}.ray AA random:samples=4)
ray_network_test(sampler_adaptive ${PROJECT_SOURCE_DIR}/scenes/${RAY_SAMPLER_SCENE}.ray AA adaptive)

# Models read straight from Blender .blend files, in both of Blender's mesh
# layouts, Zstandard- and gzip-compressed; and textures from JPEG and WebP
# files beside their PNG original; and a lens built as glass with its ray
# fans (lensElements); and checker and image textures filtered over each ray's
# footprint (textureFiltering), with one ray a pixel so aliasing would show;
# and objects that move and turn over the shutter (motion blur); and a rock field
# drawn from one shared mesh by instances; and historic lenses: hexagonal
# bokeh through a six-bladed iris (the Helios 44-2) and the Petzval's swirl;
# and the ghosts of an uncoated Speed Panchro, and the flare of the single-coated
# Nikkor 105 mm traced from the sun (ghosts and veiling glare); and the anamorphic Kowa 2x in
# front of it (tall oval bokeh, the picture unsqueezed) and the Planar f/0.7
# behind the Kollmorgen 0.73x adapter; and camera movements and bodies; and
# filters (a red filter on black-and-white film, a star filter over lamps of
# many spectra, a blue gelatin behind a color-uncorrected lens traced
# wavelength by wavelength); and emulsions, camera tubes and sensors (a still
# life on orthochromatic film printed in sepia, a studio through a 405-line
# image orthicon, a night street through a blooming CCD); and a polarizer (a
# lake whose glare and sky it darkens); and cloth (a tablecloth over a table,
# silk over a ball and a flag in a gusting wind, worked out as the scene loads); and a Polaroid (a
# birthday table through the SX-70 on its integral film, the print forty years old); and the zoom
# lens at 35 mm, and Technicolor three-strip film, and its print remixed (more cyan and magenta,
# less yellow, half the silver key), and the lab's processes on Ektachrome (pre-flashed, printed
# warm, half bleach-bypassed; and cross-processed with ENR); and a glTF figure bent into
# poses from its animations, its wood grain staying with it; and a puppet's face, by its morph
# targets.
foreach(scene IN ITEMS blend images lens_cutaway filtering motion denoise layers gltf_materials pose face instances bokeh swirl flare flare_nikkor anamorphic kollmorgen tilt rise daguerreotype filters lamps spectral emulsions tube sensor polarizer cloth polaroid zoom technicolor technicolor_remix lab lab_cross)
    add_test(NAME render_${scene}
             COMMAND ${CMAKE_COMMAND}
                     -DRAYTHROWER=$<TARGET_FILE:raythrower>
                     -DCOMPARE=$<TARGET_FILE:compare_images>
                     -DSCENE=${PROJECT_SOURCE_DIR}/scenes/${scene}_test.ray
                     -DOUTPUT=${RENDER_DIR}/${scene}_test.raw
                     -DREFERENCE=${REFERENCE_DIR}/${scene}_test.raw
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
    set_tests_properties(render_${scene} PROPERTIES FIXTURES_SETUP render_${scene} TIMEOUT 300)
    add_test(NAME roundtrip_${scene}_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/${scene}_test.ray ${RENDER_DIR})
endforeach()
# The same remix given on the command line (raythrower --film) to the plain Technicolor scene.
add_test(NAME render_technicolor_film_option
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/technicolor_test.ray
                 -DFILM=cyan=1.25,magenta=1.1,yellow=0.8,key=0.5
                 -DOUTPUT=${RENDER_DIR}/technicolor_film_option.raw
                 -DREFERENCE=${REFERENCE_DIR}/technicolor_remix_test.raw
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
set_tests_properties(render_technicolor_film_option PROPERTIES TIMEOUT 300)
# The anamorphic Kowa traces the Nikkor's flare through both lenses, and the AS11 photograph and the
# lens cutaways are heavy: each can take over five minutes under the sanitizers on loaded CI runners.
set_tests_properties(render_anamorphic render_as11_40_5927 render_lens_cutaway PROPERTIES TIMEOUT 900)

# Animation (tools/make_animation_scene.py): a ball bouncing across a floor, a
# box turning and an instanced pyramid circling, with a keyed camera and the
# shutter open half of each frame. Three frames are rendered by threads that
# step the scene, afresh frame by frame, and by engines stepped by frame
# messages, and must agree byte for byte; the last matches its reference.
add_test(NAME render_animation
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/animation_test.ray
                 -DDIR=${RENDER_DIR}/animation
                 -DFIRST=4
                 -DLAST=6
                 -DREFERENCE=${REFERENCE_DIR}/animation_test.raw
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/AnimationTest.cmake)
set_tests_properties(render_animation PROPERTIES RESOURCE_LOCK ray_network PROCESSORS 4 TIMEOUT 300)

# Characters that move (tools/make_mannequin.py): poses that loop, play once, start late and go
# backwards, an instance of one, and a puppet that talks. Each engine bends its own copy.
add_test(NAME render_play
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/play_test.ray
                 -DDIR=${RENDER_DIR}/play
                 -DFIRST=7
                 -DLAST=9
                 -DREFERENCE=${REFERENCE_DIR}/play_test.raw
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/AnimationTest.cmake)
set_tests_properties(render_play PROPERTIES RESOURCE_LOCK ray_network PROCESSORS 4 TIMEOUT 300)
# The same with the shutter open: a pose bent in steps, and an instance of it carried by an animated
# object of other steps.
add_test(NAME render_stride
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/stride_test.ray
                 -DDIR=${RENDER_DIR}/stride
                 -DFIRST=5
                 -DLAST=6
                 -DREFERENCE=${REFERENCE_DIR}/stride_test.raw
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/AnimationTest.cmake)
set_tests_properties(render_stride PROPERTIES RESOURCE_LOCK ray_network PROCESSORS 4 TIMEOUT 300)
# Characters that walk somewhere: poses in animated and moving objects, part way from one animation to
# the next.
add_test(NAME render_arrive
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/arrive_test.ray
                 -DDIR=${RENDER_DIR}/arrive
                 -DFIRST=33
                 -DLAST=34
                 -DREFERENCE=${REFERENCE_DIR}/arrive_test.raw
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/AnimationTest.cmake)
set_tests_properties(render_arrive PROPERTIES RESOURCE_LOCK ray_network PROCESSORS 4 TIMEOUT 300)
# Fur on characters that move: hairs that go with the skin and hairs that swing, blurred, one figure
# carried by an animated object.
add_test(NAME render_furred
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/furred_test.ray
                 -DDIR=${RENDER_DIR}/furred
                 -DFIRST=13
                 -DLAST=14
                 -DREFERENCE=${REFERENCE_DIR}/furred_test.raw
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/AnimationTest.cmake)
set_tests_properties(render_furred PROPERTIES RESOURCE_LOCK ray_network PROCESSORS 4 TIMEOUT 600)
add_test(NAME roundtrip_furred_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/furred_test.ray ${RENDER_DIR})
add_test(NAME roundtrip_arrive_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/arrive_test.ray ${RENDER_DIR})
add_test(NAME roundtrip_stride_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/stride_test.ray ${RENDER_DIR})
add_test(NAME roundtrip_play_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/play_test.ray ${RENDER_DIR})

# Mosswick, the furry monster, walking (tools/make_monster_walk.py): a coat grown by painted pictures on a
# skeleton, carried along, blurred.
add_test(NAME render_monster_walk
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/monster_walk_test.ray
                 -DDIR=${RENDER_DIR}/monster_walk
                 -DFIRST=13
                 -DLAST=14
                 -DREFERENCE=${REFERENCE_DIR}/monster_walk_test.raw
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/AnimationTest.cmake)
set_tests_properties(render_monster_walk PROPERTIES RESOURCE_LOCK ray_network PROCESSORS 4 TIMEOUT 600)
add_test(NAME roundtrip_monster_walk_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/monster_walk_test.ray ${RENDER_DIR})

# Moving fur (tools/make_fur_scene.py): blown by a gusty wind, limp on the
# floor, and flung out on a spinning ball. Each frame is worked out afresh or
# from the one before, and sent to engines as worked out; all must agree.
add_test(NAME render_fur_motion
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/fur_motion_test.ray
                 -DDIR=${RENDER_DIR}/fur_motion
                 -DFIRST=11
                 -DLAST=12
                 -DREFERENCE=${REFERENCE_DIR}/fur_motion_test.raw
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/AnimationTest.cmake)
set_tests_properties(render_fur_motion PROPERTIES RESOURCE_LOCK ray_network PROCESSORS 4)
# Hairs that push each other apart, and a ball that swings through a fringe.
add_test(NAME render_fur_touch
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/fur_touch_test.ray
                 -DDIR=${RENDER_DIR}/fur_touch
                 -DFIRST=17
                 -DLAST=18
                 -DREFERENCE=${REFERENCE_DIR}/fur_touch_test.raw
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/AnimationTest.cmake)
set_tests_properties(render_fur_touch PROPERTIES RESOURCE_LOCK ray_network PROCESSORS 4 TIMEOUT 600)
add_test(NAME roundtrip_fur_touch_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/fur_touch_test.ray ${RENDER_DIR})
add_test(NAME roundtrip_fur_motion_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/fur_motion_test.ray ${RENDER_DIR})
add_test(NAME roundtrip_animation_test COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/animation_test.ray ${RENDER_DIR})

# The model showcases (tools/make_model_showcases.py): public-domain glTF
# models from the Khronos sample set in their own materials, and Tranquility
# Base (tools/make_eagle_scenes.py: the Eagle on the LROC terrain with the
# flag, an astronaut and the experiments), written at 1280x720 for the README
# and gallery, tested small with a 2x2 stratified sampler.
foreach(scene IN ITEMS lantern toycar chair helmet tranquility)
    add_test(NAME render_showcase_${scene}
             COMMAND ${CMAKE_COMMAND}
                     -DRAYTHROWER=$<TARGET_FILE:raythrower>
                     -DCOMPARE=$<TARGET_FILE:compare_images>
                     -DSCENE=${PROJECT_SOURCE_DIR}/scenes/showcase_${scene}.ray
                     -DOUTPUT=${RENDER_DIR}/showcase_${scene}.raw
                     -DREFERENCE=${REFERENCE_DIR}/showcase_${scene}.raw
                     -DSIZE=128x72
                     -DAA=stratified:grid=2
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
    set_tests_properties(render_showcase_${scene} PROPERTIES FIXTURES_SETUP render_showcase_${scene} TIMEOUT 300)
    add_test(NAME roundtrip_showcase_${scene} COMMAND format_test ${PROJECT_SOURCE_DIR}/scenes/showcase_${scene}.ray ${RENDER_DIR})
endforeach()

# The channel a ray is traced in travels in its tag; it must come back from
# networked engines intact. Engines get texture images, PNGs, the sky and
# model files inside the scene, so they need no files.
foreach(scene IN ITEMS chromatic texture primitives solid_textures soft bump lights bounce bounce_hemisphere haze
                       materials projector underwater environment csg prism models benchy maps volume shapes text
                       patches nurbs curves hair fur fur_detail monster lathe extrusion implicit blob fractal subdivision displacement detail relief apollo_lenses film reseau tranquility
                       chess_dof as11_40_5903 as11_40_5927 blend images lens_cutaway panorama glow filtering motion denoise layers gltf_materials pose face instances bokeh swirl flare flare_nikkor anamorphic kollmorgen tilt rise daguerreotype filters lamps spectral emulsions tube sensor polarizer cloth polaroid clouds smoke caustics subsurface)
    ray_network_test(${scene} ${PROJECT_SOURCE_DIR}/scenes/${scene}_test.ray)
endforeach()

# Engines running several threads, which trace one shared copy of the scene
# and ask for tiles over one connection, make the same image too: scenes whose
# objects keep what a ray hit for shading (meshes, csgs, lathes, patches,
# moving objects, instances, a lens cutaway), glow, haze, motion and the adaptive
# sampler, as engines of three, three and one threads.
foreach(scene IN ITEMS csg models lathe patches nurbs curves hair fur text motion instances lens_cutaway glow haze cloth smoke caustics subsurface)
    ray_network_test(threaded_${scene} ${PROJECT_SOURCE_DIR}/scenes/${scene}_test.ray ENGINE_THREADS 3)
endforeach()
ray_network_test(cornell_caustic ${PROJECT_SOURCE_DIR}/scenes/cornell_caustic.ray AA stratified:grid=1)
ray_network_test(threaded_cornell_caustic ${PROJECT_SOURCE_DIR}/scenes/cornell_caustic.ray AA stratified:grid=1 ENGINE_THREADS 3)
# The path integrator: one random path a sample, the same on engines as on threads.
ray_network_test(cornell_path ${PROJECT_SOURCE_DIR}/scenes/cornell_path.ray AA stratified:grid=1 ENGINE_THREADS 3)
# Alpha cut-outs: the masks reach engines with the scene, and cut the same texels.
ray_network_test(cutout ${PROJECT_SOURCE_DIR}/scenes/cutout_test.ray ENGINE_THREADS 3)
ray_network_test(threaded_sampler_adaptive ${PROJECT_SOURCE_DIR}/scenes/${RAY_SAMPLER_SCENE}.ray AA adaptive ENGINE_THREADS 3)

# The passes an OpenEXR file carries (albedo, normal, depth) come back from
# networked engines with their tiles, exactly as threads make them.
ray_network_test(exr_motion ${PROJECT_SOURCE_DIR}/scenes/motion_test.ray EXR)
ray_network_test(exr_materials ${PROJECT_SOURCE_DIR}/scenes/materials_test.ray EXR)

# Progressive traces (coarse to fine, as a window watching the render does):
# the finished image is the same, byte for byte, as a top-down trace's, with
# every sampler (each pixel traced alone, or in a row's run, must come out as
# in a whole tile), the passes and denoiser, a lens, and networked engines.
foreach(index RANGE 0 ${last} 2)
    math(EXPR value_index "${index} + 1")
    list(GET RAY_SAMPLER_TESTS ${index} name)
    list(GET RAY_SAMPLER_TESTS ${value_index} sampler)
    add_test(NAME render_progressive_${name}
             COMMAND ${CMAKE_COMMAND}
                     -DRAYTHROWER=$<TARGET_FILE:raythrower>
                     -DCOMPARE=$<TARGET_FILE:compare_images>
                     -DSCENE=${PROJECT_SOURCE_DIR}/scenes/${RAY_SAMPLER_SCENE}.ray
                     -DOUTPUT=${RENDER_DIR}/progressive_${name}.raw
                     -DSELF_CHECK=ON
                     -DPROGRESSIVE=ON
                     -DSIZE=${RAY_NETWORK_SIZE}
                     -DAA=${sampler}
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
    set_tests_properties(render_progressive_${name} PROPERTIES PROCESSORS 4 TIMEOUT 300)
endforeach()
foreach(case IN ITEMS "corners|scan_test|corners" "stratified|scan_test|stratified:grid=3" "denoise|denoise_test|"
                      "lens|lens_test|" "torture|torture_test|")
    string(REPLACE "|" ";" parts "${case}")
    list(GET parts 0 name)
    list(GET parts 1 scene)
    list(GET parts 2 sampler)
    set(aa_arg "")
    if(sampler)
        set(aa_arg "-DAA=${sampler}")
    endif()
    add_test(NAME render_progressive_${name}
             COMMAND ${CMAKE_COMMAND}
                     -DRAYTHROWER=$<TARGET_FILE:raythrower>
                     -DCOMPARE=$<TARGET_FILE:compare_images>
                     -DSCENE=${PROJECT_SOURCE_DIR}/scenes/${scene}.ray
                     -DOUTPUT=${RENDER_DIR}/progressive_${name}.raw
                     -DSELF_CHECK=ON
                     -DPROGRESSIVE=ON
                     -DSIZE=${RAY_NETWORK_SIZE}
                     -DEXR=ON
                     ${aa_arg}
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
    set_tests_properties(render_progressive_${name} PROPERTIES PROCESSORS 4 TIMEOUT 600)
endforeach()
math(EXPR ray_network_port "${ray_network_port} + 1")
add_test(NAME network_progressive
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/${RAY_SAMPLER_SCENE}.ray
                 -DOUTPUT=${RENDER_DIR}/progressive_network.raw
                 -DMODE=network
                 -DSELF_CHECK=ON
                 -DPROGRESSIVE=ON
                 -DPORT=${ray_network_port}
                 -DSIZE=${RAY_NETWORK_SIZE}
                 -DAA=adaptive
                 -DENGINE_THREADS=3
                 -DEXR=ON
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/RenderTest.cmake)
set_tests_properties(network_progressive PROPERTIES PROCESSORS 4 TIMEOUT 300)

# Checkpoint and resume: a render stopped part way and picked up from its
# checkpoint is the same, byte for byte (passes and ray counts too), with
# threads and with networked engines.
add_test(NAME checkpoint_threads
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/soft_test.ray
                 -DOUTPUT=${RENDER_DIR}
                 -DNAME=checkpoint_threads
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/CheckpointTest.cmake)
set_tests_properties(checkpoint_threads PROPERTIES PROCESSORS 4 TIMEOUT 300)
add_test(NAME checkpoint_progressive
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/soft_test.ray
                 -DOUTPUT=${RENDER_DIR}
                 -DNAME=checkpoint_progressive
                 -DPROGRESSIVE=ON
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/CheckpointTest.cmake)
set_tests_properties(checkpoint_progressive PROPERTIES PROCESSORS 4 TIMEOUT 300)
math(EXPR ray_network_port "${ray_network_port} + 1")
add_test(NAME checkpoint_network
         COMMAND ${CMAKE_COMMAND}
                 -DRAYTHROWER=$<TARGET_FILE:raythrower>
                 -DCOMPARE=$<TARGET_FILE:compare_images>
                 -DSCENE=${PROJECT_SOURCE_DIR}/scenes/denoise_test.ray
                 -DOUTPUT=${RENDER_DIR}
                 -DNAME=checkpoint_network
                 -DMODE=network
                 -DPORT=${ray_network_port}
                 -DEXR=ON
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/CheckpointTest.cmake)
set_tests_properties(checkpoint_network PROPERTIES PROCESSORS 4 TIMEOUT 300)

# A standing engine (rayengine --serve): renders one after another, an animation, a busy engine,
# strangers, a killed worker, and nothing left on disk. In CI, and under the sanitizers there, where
# a leak in the service or a render's worker fails it.
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    add_test(NAME standing_engine
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/serve_test.py
                     --rayengine $<TARGET_FILE:rayengine>
                     --raythrower $<TARGET_FILE:raythrower>
                     --scenes ${PROJECT_SOURCE_DIR}/scenes
                     --work ${RENDER_DIR}/standing_engine)
    set_tests_properties(standing_engine PROPERTIES PROCESSORS 4 TIMEOUT 3000)

    # The other programs that render on a farm (1.7.2): RayCore, and the editor's logic.
    set(raycore_test_option "")
    if(RAY_BUILD_LIBRARY)
        set(raycore_test_option --raycore-test $<TARGET_FILE:raycore_test>)
    endif()
    add_test(NAME farm_clients
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/farm_clients_test.py
                     --rayengine $<TARGET_FILE:rayengine>
                     --editor-test $<TARGET_FILE:editor_test>
                     ${raycore_test_option}
                     --scenes ${PROJECT_SOURCE_DIR}/scenes
                     --work ${RENDER_DIR}/farm_clients)
    set_tests_properties(farm_clients PROPERTIES PROCESSORS 4 TIMEOUT 3000)
endif()

# PNG and Radiance HDR output, checked with Python's own zlib.
if(Python3_Interpreter_FOUND)
    add_test(NAME image_output
             COMMAND ${CMAKE_COMMAND}
                     -DRAYTHROWER=$<TARGET_FILE:raythrower>
                     -DPYTHON=${Python3_EXECUTABLE}
                     -DCHECK=${PROJECT_SOURCE_DIR}/tools/check_image.py
                     -DSCENE=${PROJECT_SOURCE_DIR}/scenes/scan_test.ray
                     -DOUTPUT=${RENDER_DIR}/image_output
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/ImageOutputTest.cmake)
    set_tests_properties(image_output PROPERTIES TIMEOUT 300)
else()
    message(STATUS "Python 3 not found: the image_output test is skipped")
endif()

# The scene editor's logic: editing, undo, tessellation, the view's camera
# against the tracer's, picking, model import, saving and the progressive
# render (no display needed).
add_test(NAME editor_logic COMMAND editor_test ${PROJECT_SOURCE_DIR}/scenes ${RENDER_DIR})
set_tests_properties(editor_logic PROPERTIES TIMEOUT 300)

# The Linux release archive's ray-editor launcher: it names missing GTK and
# OpenGL libraries with the commands to install them, and says when there
# is no display.
if(UNIX AND NOT APPLE)
    add_test(NAME editor_launcher
             COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/launcher_test.sh ${PROJECT_SOURCE_DIR}/packaging/linux/ray-editor.sh
                        ${RENDER_DIR}/launcher)
    set_tests_properties(editor_launcher PROPERTIES TIMEOUT 120)
endif()

# raythrower --spawn starts the rayengine next to it.
add_dependencies(raythrower rayengine)

# RayCore: the library's frames are raythrower's, byte for byte, with AOVs,
# progressive passes, seeds and frame steps (not a render test: CI runs it).
if(RAY_BUILD_LIBRARY)
    add_test(NAME raycore_frames
             COMMAND ${CMAKE_COMMAND}
                     -DRAYTHROWER=$<TARGET_FILE:raythrower>
                     -DRAYCORE_TEST=$<TARGET_FILE:raycore_test>
                     -DSCENE=${PROJECT_SOURCE_DIR}/scenes/scan_test.ray
                     -DSIZE=80x60
                     -DNOISY=${PROJECT_SOURCE_DIR}/scenes/cornell_path.ray
                     -DANIMATED=${PROJECT_SOURCE_DIR}/scenes/animation_test.ray
                     -DOUTPUT=${RENDER_DIR}/raycore
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/RayCoreTest.cmake)
endif()

# These take minutes under the sanitizers (the asan and tsan presets) on a busy computer:
# render_fur_motion took 1063 s with ThreadSanitizer.
set_tests_properties(render_bounce_hemisphere render_glow render_hair render_fur render_fur_detail render_fur_motion render_fur_touch
                     render_monster render_progressive_torture PROPERTIES TIMEOUT 1800)

# GitHub's check on a pull request (build.yml) runs only the tests labelled "smoke", on one Linux
# build: every scene's round trip (but RAY_CI_NOT_SMOKE's) and RAY_CI_SMOKE, which render little or nothing. Keep them cheap;
# GitHub's time costs money, and the full suite runs locally before every merge.
set(RAY_CI_SMOKE
    ray_stream_format
    shared_code
    wire_and_tasks
    lint_minmax
    lint_core_line
    image_output
    editor_logic
    render_animation)
# Round trips too slow for it: the monster's fur is grown and settled in its wind at each load. The
# torture test's round trip, with a smaller monster and everything else, stays in.
set(RAY_CI_NOT_SMOKE
    roundtrip_monster_test)

# The full run on GitHub (full.yml, by hand) renders only a handful of scenes that between them use
# most of Ray: RAY_CI_RENDERS. Every other render (render_*, network_*, ray_counts_*, checkpoint_*)
# is labelled "extended" and runs locally, on pico-dev, before a merge (the full and extended
# presets); the full run leaves it out with `ctest -LE extended`. The tests that render nothing
# (format, round trips, lint, the editor's logic, image output) are all in it. Keep this list
# short: a new feature goes into the torture test, which is in it, and its own render test is
# extended unless it adds something the list lacks.
#   render_torture             every kind of object, material, texture and light, through the
#                              double Gauss with a 5x5 stratified sampler (160x120); its ray cost
#                              too. Release jobs only: the sanitizer job leaves out "torture".
#   render_showcase_tranquility the Eagle on the LROC terrain: meshes, superquadrics, image and
#                              procedural textures, the regolith material, a film color model
#   render_animation           keyed animation and motion blur, engines stepped by frame messages
#   network_threaded_glow      multithreaded engines sharing one scene, glow and its shadow rays,
#                              byte for byte against threads
#   checkpoint_network         a stopped render resumed from its checkpoint, with EXR passes, on
#                              engines
#   ray_counts_environment     ray counts by kind (an environment map, the sun, reflection,
#                              refraction) the same on 4 threads, 2 threads and engines
set(RAY_CI_RENDERS
    render_torture
    render_showcase_tranquility
    render_animation
    network_threaded_glow
    checkpoint_network
    ray_counts_environment)
get_property(ray_all_tests DIRECTORY PROPERTY TESTS)
foreach(test IN LISTS ray_all_tests)
    if(test MATCHES "^(render|network|ray_counts|checkpoint)_" AND NOT test IN_LIST RAY_CI_RENDERS)
        get_test_property(${test} LABELS labels)
        if(NOT labels)
            set(labels "")
        endif()
        list(APPEND labels extended)
        set_tests_properties(${test} PROPERTIES LABELS "${labels}")
    elseif((test MATCHES "^roundtrip_" AND NOT test IN_LIST RAY_CI_NOT_SMOKE) OR test IN_LIST RAY_CI_SMOKE)
        get_test_property(${test} LABELS labels)
        if(NOT labels)
            set(labels "")
        endif()
        list(APPEND labels smoke)
        set_tests_properties(${test} PROPERTIES LABELS "${labels}")
    endif()
endforeach()
# The landscape tools' test takes minutes too; it runs with the extended renders.
if(TEST earth_tools)
    set_tests_properties(earth_tools PROPERTIES LABELS "slow;extended")
endif()
