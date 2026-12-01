# Unit tests (ctest --test-dir build_app). They need no game files.
# Integration tests run against the real engine library when SNF_TEST_SO points to a libS3DClient.so; by default the
# copy extracted into game/ is used if there is one.

if(NOT SNF_TEST_SO AND EXISTS "${CMAKE_SOURCE_DIR}/game/libS3DClient.so")
    set(SNF_TEST_SO "${CMAKE_SOURCE_DIR}/game/libS3DClient.so")
endif()

# The tests embed the application manifest, so paths behave as in the shipped executables (UTF-8)
set(SNF_TEST_RES "${CMAKE_CURRENT_BINARY_DIR}/test.res.obj")
add_custom_command(
    OUTPUT "${SNF_TEST_RES}"
    COMMAND "${CMAKE_RC_COMPILER}" -i "test.rc" -o "${SNF_TEST_RES}"
    DEPENDS "${CMAKE_SOURCE_DIR}/src/res/test.rc" "${CMAKE_SOURCE_DIR}/src/res/app.manifest"
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/src/res"
    VERBATIM
)
add_custom_target(snf_test_resource DEPENDS "${SNF_TEST_RES}")

# snf_add_test(<name> SOURCES ... [LIBS ...] [ARGS ...])
function(snf_add_test name)
    cmake_parse_arguments(T "" "" "SOURCES;LIBS;ARGS" ${ARGN})
    add_executable(${name} ${T_SOURCES})
    add_dependencies(${name} snf_test_resource)
    target_link_libraries(${name} PRIVATE ${T_LIBS} "${SNF_TEST_RES}")
    add_custom_command(TARGET ${name} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${SNF_SDL2_DLL}" "$<TARGET_FILE_DIR:${name}>/SDL2.dll"
        VERBATIM)
    add_test(NAME ${name} COMMAND ${name} ${T_ARGS} WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
endfunction()

set_source_files_properties("${CMAKE_SOURCE_DIR}/third_party/miniz/miniz.c" PROPERTIES COMPILE_OPTIONS -Wno-type-limits)

snf_add_test(test_android_fs SOURCES test_android_fs.cpp LIBS snf_guest)
snf_add_test(test_elf32_loader SOURCES test_elf32_loader.cpp LIBS snf_guest)
snf_add_test(test_guest_heap SOURCES test_guest_heap.cpp LIBS snf_guest)
snf_add_test(test_guest_patch SOURCES test_guest_patch.cpp LIBS snf_guest)
snf_add_test(test_gles_codecs SOURCES test_gles_codecs.cpp LIBS snf_gles_codecs)
snf_add_test(test_config SOURCES test_config.cpp LIBS snf_common)
snf_add_test(test_input_bindings
    SOURCES test_input_bindings.cpp "${CMAKE_SOURCE_DIR}/src/host/input_bindings.cpp" LIBS snf_common)
snf_add_test(test_common SOURCES test_common.cpp LIBS snf_common)
snf_add_test(test_extractor
    SOURCES test_extractor.cpp "${CMAKE_SOURCE_DIR}/src/launcher/extractor.cpp"
            "${CMAKE_SOURCE_DIR}/third_party/miniz/miniz.c" "${CMAKE_SOURCE_DIR}/third_party/miniz/miniz_tdef.c"
            "${CMAKE_SOURCE_DIR}/third_party/miniz/miniz_tinfl.c" "${CMAKE_SOURCE_DIR}/third_party/miniz/miniz_zip.c"
    LIBS snf_common)
target_include_directories(test_extractor PRIVATE "${CMAKE_SOURCE_DIR}/src/launcher")

if(SNF_TEST_SO)
    snf_add_test(test_engine_image
        SOURCES test_engine_image.cpp
                "${CMAKE_SOURCE_DIR}/src/host/engine_patches.cpp"
                "${CMAKE_SOURCE_DIR}/src/mods/soft_mod_patches.cpp"
        LIBS snf_guest snf_common
        ARGS "${SNF_TEST_SO}")
else()
    message(STATUS "SNF_TEST_SO not set and no game/libS3DClient.so: skipping the engine image test")
endif()
