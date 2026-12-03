cmake_minimum_required(VERSION 3.18)

# Build Universal Binary (Apple Silicon + Intel) by default on macOS
if(APPLE)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Target macOS architectures")
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS deployment version")
endif()

project(KuanfuArenaFFGL
    VERSION 1.1.0
    DESCRIPTION "Native FFGL 2.2 OpenGL 4.1 effects for Resolume Arena (Windows & macOS)"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Statically link MSVC runtime (/MT) on Windows so DLLs run on any PC without VC++ Redistributable issues
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# Locate local Resolume FFGL SDK or automatically fetch the exact pinned commit
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/sdk/source/lib/FFGLSDK.cpp")
    set(FFGL_SDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/sdk")
    message(STATUS "Using local Resolume FFGL SDK at: ${FFGL_SDK_DIR}")
else()
    include(FetchContent)
    message(STATUS "Fetching Resolume FFGL SDK (pinned commit 5b6e0784)...")
    FetchContent_Declare(
        resolume_ffgl_sdk
        GIT_REPOSITORY https://github.com/resolume/ffgl.git
        GIT_TAG        5b6e07840277df9ec35a228b9eb067636316350f
        GIT_SHALLOW    TRUE
    )
    FetchContent_Populate(resolume_ffgl_sdk)
    set(FFGL_SDK_DIR "${resolume_ffgl_sdk_SOURCE_DIR}")
endif()

# Output all built plugins cleanly into <build>/plugins/
set(KUANFU_PLUGIN_OUT_DIR "${CMAKE_BINARY_DIR}/plugins")

function(add_kuanfu_ffgl_plugin TARGET_NAME SOURCE_FILE)
    if(APPLE)
        add_library(${TARGET_NAME} MODULE
            "${FFGL_SDK_DIR}/source/lib/FFGLSDK.cpp"
            "${SOURCE_FILE}"
        )

        set(PLUGIN_TARGET_NAME "${TARGET_NAME}")
        set(PLIST_FILE "${CMAKE_CURRENT_BINARY_DIR}/${TARGET_NAME}-Info.plist")
        configure_file(
            "${CMAKE_CURRENT_SOURCE_DIR}/cmake/Info.plist.in"
            "${PLIST_FILE}"
            @ONLY
        )

        set_target_properties(${TARGET_NAME} PROPERTIES
            BUNDLE TRUE
            BUNDLE_EXTENSION "bundle"
            PREFIX ""
            MACOSX_BUNDLE_INFO_PLIST "${PLIST_FILE}"
            LIBRARY_OUTPUT_DIRECTORY "${KUANFU_PLUGIN_OUT_DIR}"
        )

        target_compile_definitions(${TARGET_NAME} PRIVATE
            TARGET_OS_MAC=1
            GL_SILENCE_DEPRECATION
        )

        target_compile_options(${TARGET_NAME} PRIVATE
            -Wall
            -Wno-deprecated-declarations
            -Wno-unused-variable
            -Wno-unknown-pragmas
        )

        target_link_libraries(${TARGET_NAME} PRIVATE
            "-framework OpenGL"
            "-framework Carbon"
            "-framework CoreFoundation"
            "-framework CoreGraphics"
            "-framework CoreText"
        )
    elseif(WIN32)
        add_library(${TARGET_NAME} SHARED
            "${FFGL_SDK_DIR}/source/lib/FFGLSDK.cpp"
            "${SOURCE_FILE}"
            "${FFGL_SDK_DIR}/build/windows/FFGLPlugins.def"
        )

        set_target_properties(${TARGET_NAME} PROPERTIES
            PREFIX ""
            RUNTIME_OUTPUT_DIRECTORY "${KUANFU_PLUGIN_OUT_DIR}"
            RUNTIME_OUTPUT_DIRECTORY_RELEASE "${KUANFU_PLUGIN_OUT_DIR}"
            RUNTIME_OUTPUT_DIRECTORY_DEBUG "${KUANFU_PLUGIN_OUT_DIR}"
        )

        target_include_directories(${TARGET_NAME} PRIVATE
            "${FFGL_SDK_DIR}/deps/glew-2.1.0/include"
        )

        target_compile_definitions(${TARGET_NAME} PRIVATE
            WIN32
            _WINDOWS
            _USRDLL
            GLEW_STATIC
            NOMINMAX
        )

        if(MSVC)
            target_compile_options(${TARGET_NAME} PRIVATE /W3 /EHsc)
            target_link_options(${TARGET_NAME} PRIVATE /OPT:REF /OPT:ICF)
        endif()

        target_link_libraries(${TARGET_NAME} PRIVATE
            "${FFGL_SDK_DIR}/deps/glew-2.1.0/lib/Release/x64/glew32s.lib"
            opengl32
            gdi32
            user32
        )
    else()
        message(FATAL_ERROR "Unsupported platform: only Windows (x64) and macOS (arm64/x86_64) are supported.")
    endif()

    target_include_directories(${TARGET_NAME} PRIVATE
        "${FFGL_SDK_DIR}/source/lib"
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
    )
endfunction()

add_kuanfu_ffgl_plugin(KuanfuASCII       "${CMAKE_CURRENT_SOURCE_DIR}/src/KuanfuASCII.cpp")
add_kuanfu_ffgl_plugin(KuanfuHalftone    "${CMAKE_CURRENT_SOURCE_DIR}/src/KuanfuHalftone.cpp")
add_kuanfu_ffgl_plugin(KuanfuBlobTrack   "${CMAKE_CURRENT_SOURCE_DIR}/src/KuanfuBlobTrack.cpp")
add_kuanfu_ffgl_plugin(KuanfuGradientMap "${CMAKE_CURRENT_SOURCE_DIR}/src/KuanfuGradientMap.cpp")
