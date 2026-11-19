# Headless screenshot image-diff tests: ctest --test-dir <build> -L imagediff
# First run: GE_TEST_BLESS=1 ctest ... writes the references (ROM-derived,
# kept in GE_TEST_REFDIR outside the repo). Needs MIDAS_DEV_HARNESS=ON.
set(GE_TEST_ROM "${CMAKE_SOURCE_DIR}/baserom.u.z64" CACHE FILEPATH "ROM for the image tests")
set(GE_TEST_REFDIR "${CMAKE_BINARY_DIR}/imagediff_ref" CACHE PATH "reference screenshots (never committed)")
set(GE_TEST_EXTRA "" CACHE PATH "optional Data/ overlay (HD fonts/textures) copied into each test run")
set(_run ${CMAKE_CURRENT_SOURCE_DIR}/run_scene.sh)
function(ge_image_test name frames)
    add_test(NAME imagediff_${name}
             COMMAND ${_run} $<TARGET_FILE:ge> ${GE_TEST_ROM} ${GE_TEST_REFDIR} ${name} ${frames} ${ARGN})
    set_tests_properties(imagediff_${name} PROPERTIES LABELS imagediff SKIP_RETURN_CODE 77 TIMEOUT 900
                         ENVIRONMENT "GE_TEST_EXTRA=${GE_TEST_EXTRA}")
endfunction()
ge_image_test(dam_start 600 GE_STAGE=dam)
ge_image_test(dam_post_bloom 600 GE_STAGE=dam ini:bloom=1 ini:post_aa=1)
ge_image_test(menu_graphics 240 GE_MENU=graphics)
ge_image_test(menu_video 240 GE_MENU=video)
ge_image_test(mission_select 300 GE_MENU=imissions)
