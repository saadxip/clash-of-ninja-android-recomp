# Each private recompile has its own dispatch table and global state.
set(GCN ${VENDOR}/gcn-recomp)
set(RT ${GCN}/runtime)
file(GLOB_RECURSE CORE CONFIGURE_DEPENDS "${RT}/*.cpp")
list(REMOVE_ITEM CORE ${RT}/main.cpp ${RT}/input_map.cpp ${RT}/ffb.cpp ${RT}/audio_sdl.cpp
    ${RT}/record.cpp ${RT}/audio_stub.cpp ${RT}/bench_main.cpp ${RT}/gx/render_stub.cpp)
file(GLOB MANIFESTS CONFIGURE_DEPENDS "${ROOT}/private/*/sources.cmake")
foreach(MANIFEST IN LISTS MANIFESTS)
    get_filename_component(RECOMP_GEN_DIR "${MANIFEST}" DIRECTORY)
    get_filename_component(ID "${RECOMP_GEN_DIR}" NAME)
    if(NOT ID MATCHES "^(GNREDA|GNUEDA|GNRJDA|G3NJDA|G4NJDA|TEST00)$")
        message(FATAL_ERROR "Unknown project")
    endif()
    file(READ "${RECOMP_GEN_DIR}/sha1" SHA)
    string(STRIP "${SHA}" SHA)
    include("${MANIFEST}")
    add_library(game_${ID} SHARED game.cpp stages.cpp ${CORE} ${GCN}/android/audio_aaudio.cpp
        ${RT}/gx/glad_es/src/gles2.c ${RECOMP_SOURCES})
    target_include_directories(game_${ID} PRIVATE ${ROOT}/src/mods ${RT} ${RT}/gx/glad_es/include ${RECOMP_GEN_DIR})
    target_compile_definitions(game_${ID} PRIVATE GCN_DISC_ID="${ID}" GCN_LOG_TAG="Ember"
        GCN_GAME_TITLE="${ID}" EXPECT_DOL="${SHA}" GCN_GL_ES GCN_GL_ES30)
    target_compile_options(game_${ID} PRIVATE -O2 -fno-strict-aliasing -fwrapv -ffp-contract=off
        -Wno-unused-label -Wno-unused-variable -Wno-parentheses-equality)
    target_link_libraries(game_${ID} PRIVATE EGL log aaudio android dl)
endforeach()

# Android on-device compiler. No game objects or disc contents at build time.
add_library(game_device SHARED game.cpp stages.cpp device/compiler.cpp
  ${CORE} ${GCN}/android/audio_aaudio.cpp ${RT}/gx/glad_es/src/gles2.c)
target_include_directories(game_device PRIVATE ${ROOT}/src/mods ${RT} ${RT}/gx/glad_es/include)
target_compile_definitions(game_device PRIVATE EMBER_DEVICE GCN_LOG_TAG="Ember"
    GCN_GAME_TITLE="Ember" EXPECT_DOL="device" GCN_GL_ES GCN_GL_ES30)
target_compile_options(game_device PRIVATE -O2 -fno-strict-aliasing -fwrapv -ffp-contract=off
    -Wno-unused-label -Wno-unused-variable -Wno-parentheses-equality)
target_link_libraries(game_device PRIVATE EGL log aaudio android dl)
