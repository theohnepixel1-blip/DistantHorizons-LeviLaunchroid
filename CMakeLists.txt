cmake_minimum_required(VERSION 3.22)

project(DistantHorizons-LeviLaunchroid LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# The launcher requires manifest "name" to be a folder name: letters, digits,
# '.', '_' or '-', starting with a letter or digit. Use MOD_ID for it.
set(MOD_ID "distant_horizons" CACHE STRING "LeviLauncher mod package directory name")
if(NOT MOD_ID MATCHES "^[A-Za-z0-9][A-Za-z0-9._-]*$")
    message(FATAL_ERROR "MOD_ID must be a folder name (letters, digits, '.', '_' or '-', starting with a letter or digit): ${MOD_ID}")
endif()
set(MOD_AUTHOR "theohnepixel1-blip" CACHE STRING "Author")
set(MOD_VERSION "0.1.2" CACHE STRING "Mod version" FORCE)
set(MOD_LIBRARY_NAME "distanthorizons" CACHE STRING "Library name without lib prefix or .so suffix")
set(MOD_MINECRAFT_VERSIONS "[\"1.26.*\"]" CACHE STRING "JSON array for manifest minecraft_versions")

# The repository stays text-only. Fetch the pinned stb headers on first
# configure, and generate the block textures / icon when they are absent.
set(DH_STB_COMMIT "21866938dc8288aec83f31bb02e655a0d3847cd7")
set(DH_STB_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb")
file(MAKE_DIRECTORY "${DH_STB_DIR}")

function(dh_fetch_stb file_name expected_hash)
    if(EXISTS "${DH_STB_DIR}/${file_name}")
        return()
    endif()
    message(STATUS "Downloading ${file_name} from stb ${DH_STB_COMMIT}")
    file(DOWNLOAD
        "https://raw.githubusercontent.com/nothings/stb/${DH_STB_COMMIT}/${file_name}"
        "${DH_STB_DIR}/${file_name}"
        EXPECTED_HASH SHA256=${expected_hash}
        TLS_VERIFY ON
        STATUS download_status)
    list(GET download_status 0 download_code)
    if(NOT download_code EQUAL 0)
        list(GET download_status 1 download_message)
        message(FATAL_ERROR "Could not fetch ${file_name}: ${download_message}")
    endif()
endfunction()

dh_fetch_stb(stb_image.h dfc2aadda6295f67f677587773f25e5bf8c8ad427ed0db7c518525c91e72e020)
dh_fetch_stb(stb_image_write.h 5d89edc8bffd848f3e138b2a1dbec67aadbed591894bde16ade7c83dc233af9b)

if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/resources/icon.png")
    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND)
        execute_process(
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make_assets.py"
            RESULT_VARIABLE asset_result
            OUTPUT_QUIET)
        if(NOT asset_result EQUAL 0)
            message(WARNING "Asset generation failed. Install Pillow and run scripts/make_assets.py")
        endif()
    else()
        message(WARNING "Python 3 not found. Install Pillow and run scripts/make_assets.py for textures")
    endif()
endif()

add_library(dh_core STATIC
    src/core/BlockTable.cpp
    src/core/LodBuilder.cpp
    src/core/LodEngine.cpp
    src/core/LodMesh.cpp
    src/core/LodTiles.cpp
    src/core/SelfTest.cpp
    src/core/StbImpl.cpp
    src/core/TextureAtlas.cpp
    src/core/WorldSource.cpp
)
target_include_directories(dh_core PUBLIC src)
target_include_directories(dh_core PRIVATE third_party third_party/stb)
target_compile_options(dh_core PRIVATE
    $<$<COMPILE_LANG_AND_ID:CXX,Clang,GNU>:-Wall -Wextra -Wpedantic>)

if(NOT ANDROID)
    add_executable(dh_tests tests/core_tests.cpp)
    target_link_libraries(dh_tests PRIVATE dh_core)
    target_include_directories(dh_tests PRIVATE third_party)

    add_executable(dh_preview tools/preview.cpp)
    target_link_libraries(dh_preview PRIVATE dh_core)
    target_include_directories(dh_preview PRIVATE third_party third_party/stb)

    enable_testing()
    add_test(NAME core_tests COMMAND dh_tests)
    return()
endif()

# ---------------------------------------------------------------------------
# Android native mod
# ---------------------------------------------------------------------------
include(FetchContent)

set(FETCHCONTENT_QUIET OFF)

FetchContent_Declare(
    preloader_android
    GIT_REPOSITORY https://github.com/LiteLDev/preloader-android.git
    GIT_TAG 0.2.2
    SOURCE_SUBDIR cmake/preloader-sdk
)
FetchContent_Declare(
    nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.11.3
)

FetchContent_MakeAvailable(preloader_android nlohmann_json)

if(NOT TARGET preloader)
    add_subdirectory("${preloader_android_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/_preloader_android")
endif()

find_library(log-lib log REQUIRED)

add_library(${MOD_LIBRARY_NAME} SHARED
    src/mod/DhMod.cpp
)

target_include_directories(${MOD_LIBRARY_NAME} PRIVATE
    src
    "${preloader_android_SOURCE_DIR}/include"
)
target_compile_options(${MOD_LIBRARY_NAME} PRIVATE
    $<$<COMPILE_LANG_AND_ID:CXX,Clang,GNU>:-fvisibility=hidden -fvisibility-inlines-hidden>)
target_link_options(${MOD_LIBRARY_NAME} PRIVATE "-Wl,-z,max-page-size=16384")
target_link_libraries(${MOD_LIBRARY_NAME} PRIVATE
    dh_core
    preloader
    nlohmann_json::nlohmann_json
    ${log-lib}
)

if(CMAKE_STRIP)
    add_custom_command(TARGET ${MOD_LIBRARY_NAME} POST_BUILD
        COMMAND "${CMAKE_STRIP}" --strip-unneeded "$<TARGET_FILE:${MOD_LIBRARY_NAME}>"
        COMMENT "Stripping ${MOD_LIBRARY_NAME}"
        VERBATIM)
endif()

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/manifest.json.in"
    "${CMAKE_CURRENT_BINARY_DIR}/manifest.json"
    @ONLY
)

set(PACKAGE_ROOT "${CMAKE_CURRENT_BINARY_DIR}/package")
set(MOD_DIR "${PACKAGE_ROOT}/${MOD_ID}")
set(MCMMOD_FILE "${CMAKE_CURRENT_BINARY_DIR}/${MOD_ID}-${MOD_VERSION}-arm64-v8a.mcmod")

# .mcmod: manifest at the zip root (the format LeviLauncher installs directly).
add_custom_target(mcmod
    COMMAND "${CMAKE_COMMAND}" -E rm -rf "${PACKAGE_ROOT}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${MOD_DIR}"
    COMMAND "${CMAKE_COMMAND}" -E copy "$<TARGET_FILE:${MOD_LIBRARY_NAME}>" "${MOD_DIR}/lib${MOD_LIBRARY_NAME}.so"
    COMMAND "${CMAKE_COMMAND}" -E copy "${CMAKE_CURRENT_BINARY_DIR}/manifest.json" "${MOD_DIR}/manifest.json"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/config" "${MOD_DIR}/config"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/resources" "${MOD_DIR}/resources"
    COMMAND "${CMAKE_COMMAND}" -E chdir "${MOD_DIR}" "${CMAKE_COMMAND}" -E tar "cf" "${MCMMOD_FILE}"
            --format=zip manifest.json "lib${MOD_LIBRARY_NAME}.so" config resources
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
    DEPENDS ${MOD_LIBRARY_NAME}
    COMMENT "Packaging ${MOD_ID} as .mcmod"
    VERBATIM)
