cmake_minimum_required(VERSION 3.20)
project(Nuke13_OCIOv2_Upgrade LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# Platform-aware default Nuke 13 installation paths
if(WIN32)
    set(_DEFAULT_NUKE_DIR "C:/Program Files/Nuke13.0v2")
elseif(APPLE)
    set(_DEFAULT_NUKE_DIR "/Applications/Nuke13.0v2/Nuke13.0v2.app/Contents/MacOS")
else()
    set(_DEFAULT_NUKE_DIR "/usr/local/Nuke13.0v2")
endif()

set(NUKE_INSTALL_DIR "${_DEFAULT_NUKE_DIR}" CACHE PATH "Path to Nuke 13.0 installation")
set(OCIO_INSTALL_DIR "${CMAKE_SOURCE_DIR}/build/ocio_install" CACHE PATH "Path to installed OpenColorIO v2.x")
set(DIST_DIR "${CMAKE_SOURCE_DIR}/dist" CACHE PATH "Output directory for Nuke plugins and tools")

# Locate OpenColorIO v2.x
list(PREPEND CMAKE_PREFIX_PATH "${OCIO_INSTALL_DIR}")
find_package(OpenColorIO CONFIG REQUIRED)
message(STATUS "Found OpenColorIO: ${OpenColorIO_VERSION}")

# Locate Nuke 13.0 NDK headers & DDImage library
if(APPLE AND EXISTS "${NUKE_INSTALL_DIR}/../Resources/include")
    set(NUKE_INCLUDE_DIR "${NUKE_INSTALL_DIR}/../Resources/include")
else()
    set(NUKE_INCLUDE_DIR "${NUKE_INSTALL_DIR}/include")
endif()

find_library(NUKE_DDIMAGE_LIB
    NAMES DDImage libDDImage
    PATHS "${NUKE_INSTALL_DIR}" "${NUKE_INSTALL_DIR}/lib"
    NO_DEFAULT_PATH
    REQUIRED
)
message(STATUS "Found Nuke NDK include: ${NUKE_INCLUDE_DIR}")
message(STATUS "Found Nuke DDImage lib: ${NUKE_DDIMAGE_LIB}")

# Common runtime helper library (static, linked into each Nuke plugin)
add_library(OCIOv2Common STATIC
    src/common/OCIOv2Context.h
    src/common/OCIOv2Context.cpp
)
target_include_directories(OCIOv2Common PUBLIC
    "${CMAKE_SOURCE_DIR}/src/common"
    "${NUKE_INCLUDE_DIR}"
)
target_link_libraries(OCIOv2Common PUBLIC
    OpenColorIO::OpenColorIO
    "${NUKE_DDIMAGE_LIB}"
)
if(MSVC)
    target_compile_definitions(OCIOv2Common PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS _DISABLE_CONSTEXPR_MUTEX_CONSTRUCTOR)
    target_compile_options(OCIOv2Common PRIVATE /W3 /EHsc /bigobj)
else()
    target_compile_options(OCIOv2Common PRIVATE -Wall -Wno-deprecated-declarations -fPIC)
    if(UNIX AND NOT APPLE)
        # Nuke 13.0 on Linux uses the GCC 6.3.1 pre-C++11 ABI (_GLIBCXX_USE_CXX11_ABI=0)
        option(NUKE13_LINUX_OLD_CXX_ABI "Use _GLIBCXX_USE_CXX11_ABI=0 for Nuke 13.0 Linux NDK" ON)
        if(NUKE13_LINUX_OLD_CXX_ABI)
            target_compile_definitions(OCIOv2Common PUBLIC _GLIBCXX_USE_CXX11_ABI=0)
        endif()
    endif()
endif()

# Helper function to add a cross-platform Nuke NDK plugin (.dll / .dylib / .so)
function(add_nuke_ocio_plugin PLUGIN_NAME SOURCE_FILE)
    add_library(${PLUGIN_NAME} MODULE ${SOURCE_FILE})
    target_link_libraries(${PLUGIN_NAME} PRIVATE OCIOv2Common)
    set_target_properties(${PLUGIN_NAME} PROPERTIES
        PREFIX ""
        OUTPUT_NAME "${PLUGIN_NAME}"
        RUNTIME_OUTPUT_DIRECTORY "${DIST_DIR}"
        RUNTIME_OUTPUT_DIRECTORY_RELEASE "${DIST_DIR}"
        LIBRARY_OUTPUT_DIRECTORY "${DIST_DIR}"
        LIBRARY_OUTPUT_DIRECTORY_RELEASE "${DIST_DIR}"
    )
    if(MSVC)
        target_compile_options(${PLUGIN_NAME} PRIVATE /W3 /EHsc)
    elseif(APPLE)
        set_target_properties(${PLUGIN_NAME} PROPERTIES
            SUFFIX ".dylib"
            BUILD_WITH_INSTALL_RPATH TRUE
            INSTALL_RPATH "@loader_path"
        )
        target_link_options(${PLUGIN_NAME} PRIVATE -undefined dynamic_lookup)
    else()
        set_target_properties(${PLUGIN_NAME} PROPERTIES
            SUFFIX ".so"
            BUILD_WITH_INSTALL_RPATH TRUE
            INSTALL_RPATH "$ORIGIN"
        )
    endif()
endfunction()

add_nuke_ocio_plugin(OCIOv2ColorSpace     src/plugins/OCIOv2ColorSpace.cpp)
add_nuke_ocio_plugin(OCIOv2Display        src/plugins/OCIOv2Display.cpp)
add_nuke_ocio_plugin(OCIOv2FileTransform  src/plugins/OCIOv2FileTransform.cpp)
add_nuke_ocio_plugin(OCIOv2LookTransform  src/plugins/OCIOv2LookTransform.cpp)
add_nuke_ocio_plugin(OCIOv2CDLTransform   src/plugins/OCIOv2CDLTransform.cpp)
add_nuke_ocio_plugin(OCIOv2NamedTransform src/plugins/OCIOv2NamedTransform.cpp)

# Fast JSON config inspector CLI for Python bridge inside Nuke 13.0
add_executable(ociov2_inspect src/tools/ociov2_inspect.cpp)
target_link_libraries(ociov2_inspect PRIVATE OpenColorIO::OpenColorIO)
set_target_properties(ociov2_inspect PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${DIST_DIR}/bin"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${DIST_DIR}/bin"
)
if(MSVC)
    target_compile_definitions(ociov2_inspect PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS _DISABLE_CONSTEXPR_MUTEX_CONSTRUCTOR)
elseif(APPLE)
    set_target_properties(ociov2_inspect PROPERTIES
        BUILD_WITH_INSTALL_RPATH TRUE
        INSTALL_RPATH "@loader_path/.."
    )
else()
    set_target_properties(ociov2_inspect PROPERTIES
        BUILD_WITH_INSTALL_RPATH TRUE
        INSTALL_RPATH "$ORIGIN/.."
    )
endif()
