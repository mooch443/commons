cmake_minimum_required(VERSION 3.31)
cmake_policy(SET CMP0091 NEW)
set(_commons_msvc_runtime_inherited OFF)
if(DEFINED CMAKE_MSVC_RUNTIME_LIBRARY)
    set(_commons_msvc_runtime_inherited ON)
else()
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
if(POLICY CMP0114)
  cmake_policy(PUSH)
  cmake_policy(SET CMP0114 NEW)
endif()
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()

project(commons LANGUAGES CXX C ASM_NASM)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_GENERATOR MATCHES "^Ninja"
        AND CMAKE_VERSION VERSION_LESS 3.26)
    message(FATAL_ERROR "Linux Ninja builds require CMake 3.26 or newer for ExternalProject install byproducts.")
endif()

include(ExternalProject)
include(FetchContent)
find_package(Git REQUIRED)

set(CMAKE_MODULE_PATH ${CMAKE_CURRENT_SOURCE_DIR}/CMakeModules )
include(CommonsMacOSVersion)

message("CXX FLAGS: " ${CMAKE_CXX_FLAGS})

function(commons_log_option option_name)
    if(DEFINED ${option_name})
        message(STATUS "[COMMONS CONFIG]   ${option_name}=${${option_name}}")
    else()
        message(STATUS "[COMMONS CONFIG]   ${option_name}=<UNDEFINED>")
    endif()
endfunction()

function(commons_strip_deprecated_apple_undefined_flag flag_var)
    if(NOT APPLE)
        return()
    endif()

    set(_value "${${flag_var}}")
    string(REPLACE "-Wl,-undefined,error" "" _value "${_value}")
    string(REGEX REPLACE "[ \t]+" " " _value "${_value}")
    string(STRIP "${_value}" _value)
    set(${flag_var} "${_value}" PARENT_SCOPE)

    get_property(_has_cache CACHE ${flag_var} PROPERTY TYPE SET)
    if(_has_cache)
        set(${flag_var} "${_value}" CACHE STRING "Sanitized Apple linker flags" FORCE)
    endif()
endfunction()

function(commons_log_selected_options)
    message(STATUS "[COMMONS CONFIG] Selected options:")
    foreach(option_name IN ITEMS
        COMMONS_WITH_OPENGL
        COMMONS_BUILD_GLFW
        COMMONS_GLFW_UPDATE_DISCONNECTED
        COMMONS_BUILD_PNG
        COMMONS_BUILD_ZIP
        COMMONS_BUILD_EXAMPLES
        COMMONS_FOR_JS
        COMMONS_BUILD_ZLIB
        COMMONS_BUILD_OPENCV
        COMMONS_CONDA_PACKAGE_INSTALL
        CMN_USE_OPENGL2
        WITH_FFMPEG
        COMMONS_BUILD_HTTPD
        COMMONS_ENABLE_MODULES
        COMMONS_ENABLE_EXPERIMENTAL_GCC_MODULES
        COMMONS_DISPATCHER_REQUIRE_EXPLICIT_INSTANCE
        COMMONS_SPLIT_SHARED_LIBS
        NO_PUT_TIME
        OPENCV_EXTRA_FLAGS
        COMMONS_NO_PYTHON
    )
        commons_log_option(${option_name})
    endforeach()

    if(DEFINED TREX_ENABLE_SHARED_INTERNAL_LIBS)
        commons_log_option(TREX_ENABLE_SHARED_INTERNAL_LIBS)
    endif()

    if(APPLE AND DEFINED COMMONS_MACOS_VERSION)
        commons_log_option(COMMONS_MACOS_VERSION)
    endif()
endfunction()

if(APPLE)
    option(COMMONS_WITH_OPENGL OFF)
else()
    option(COMMONS_WITH_OPENGL ON)
endif()
option(COMMONS_BUILD_GLFW "Build the bundled GLFW" ON)
set(_commons_glfw_update_disconnected_default OFF)
if(CMAKE_VERSION VERSION_GREATER_EQUAL "3.27")
    set(_commons_glfw_update_disconnected_default ON)
endif()
option(COMMONS_GLFW_UPDATE_DISCONNECTED "Skip routine GLFW updates; disable to fetch a new GLFW tag" ${_commons_glfw_update_disconnected_default})
option(COMMONS_BUILD_PNG "Build the bundled libpng instead of using the environment provider" ON)
option(COMMONS_BUILD_ZIP "Build the bundled libzip instead of using the environment provider" ON)
option(COMMONS_BUILD_EXAMPLES "Build commons examples" OFF)
option(COMMONS_FOR_JS "Build commons for JavaScript/WebAssembly" OFF)
option(COMMONS_BUILD_LAYOUT_PREVIEW "Build the VS Code WebAssembly layout preview" OFF)
option(COMMONS_BUILD_ZLIB "Build the bundled zlib instead of using the environment provider" ON)
option(COMMONS_BUILD_OPENCV "Build the bundled OpenCV instead of using the environment provider" ON)
option(COMMONS_CONDA_PACKAGE_INSTALL "Build commons as part of the Conda package" OFF)
option(CMN_USE_OPENGL2 "Use OpenGL 2" OFF)
option(WITH_FFMPEG "Compile with ffmpeg streaming support" ON)
option(COMMONS_BUILD_HTTPD "Compile with libmicrohttpd (enable web features)" OFF)
option(COMMONS_ENABLE_MODULES "Build commons with C++ named module interfaces." OFF)
option(COMMONS_ENABLE_EXPERIMENTAL_GCC_MODULES "Allow the commons module build on GCC in experimental mode." OFF)
option(COMMONS_DISPATCHER_REQUIRE_EXPLICIT_INSTANCE "Require explicit dispatcher installation instead of per-image auto-creation." OFF)
option(COMMONS_SPLIT_SHARED_LIBS "Build commons as separate shared libraries per layer when shared internal libs are enabled." OFF)
option(NO_PUT_TIME "Disables std::put_time usage" OFF)
option(OPENCV_EXTRA_FLAGS "OpenCV extra CMake flags" "")
option(COMMONS_NO_PYTHON "Disable Python support" ${EMSCRIPTEN})
set(OPENCV_EXTRA_FLAGS "")

if(MSVC AND NOT _commons_msvc_runtime_inherited)
    if(NOT COMMONS_BUILD_OPENCV OR NOT COMMONS_BUILD_PNG OR NOT COMMONS_BUILD_ZIP OR NOT COMMONS_BUILD_ZLIB)
        set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
    endif()
endif()

message(STATUS "CMAKE_CXX_COMPILER_ID: ${CMAKE_CXX_COMPILER_ID}")
message(STATUS "CMAKE_CXX_COMPILER_VERSION: ${CMAKE_CXX_COMPILER_VERSION}")

if(MSVC)
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} /Zc:__cplusplus /MP")
endif()

set(CMAKE_CXX_STANDARD 23)
if(MSVC)
    message(STATUS "Using latest C++ standard.")
else()
    message(STATUS "Using c++${CMAKE_CXX_STANDARD} standard.")
endif()

set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

string( TOUPPER "${CMAKE_BUILD_TYPE}" CMAKE_BUILD_TYPE )
set_property(GLOBAL PROPERTY DEBUG_CONFIGURATIONS "Debug;DEBUG;")

if(APPLE)
    commons_detect_macos_version(COMMONS_MACOS_VERSION)
endif()

if(APPLE AND "${COMMONS_MACOS_VERSION}" VERSION_LESS "10.12")
    message(STATUS "This system does not support MetalKit (detected version: ${COMMONS_MACOS_VERSION}), enabling OpenGL.")
    SET(COMMONS_WITH_OPENGL ON CACHE BOOL "" FORCE)
elseif(APPLE)
    message(STATUS "MetalKit support detected (version: ${COMMONS_MACOS_VERSION}).")
else()
    message(STATUS "Non-Apple systems use OpenGL.")
    SET(COMMONS_WITH_OPENGL ON CACHE BOOL "" FORCE)
endif()

commons_log_selected_options()

if(COMMONS_DISPATCHER_REQUIRE_EXPLICIT_INSTANCE)
    add_compile_definitions(COMMONS_DISPATCHER_REQUIRE_EXPLICIT_INSTANCE=1)
endif()

if(NO_PUT_TIME)
    add_definitions(-DNO_PUT_TIME=true)
endif()

set(CONDA_PREFIX $ENV{CONDA_PREFIX} CACHE PATH "CONDA_PREFIX if set during cmake")
if(CONDA_PREFIX)
    message(STATUS "CONDA_PREFIX=${CONDA_PREFIX}")
endif()

if(COMMONS_CONDA_PACKAGE_INSTALL)
    set(CMAKE_BUILD_RPATH "${CONDA_PREFIX}/lib")
    
    list(FIND CMAKE_PLATFORM_IMPLICIT_LINK_DIRECTORIES "${CMAKE_INSTALL_PREFIX}/lib" isSystemDir)
    if("${isSystemDir}" STREQUAL "-1")
        set(CMAKE_INSTALL_RPATH "${CMAKE_INSTALL_PREFIX}/lib")
    endif("${isSystemDir}" STREQUAL "-1")
endif()

set(CMAKE_DEBUG_POSTFIX -d)

foreach(flag_var
    CMAKE_EXE_LINKER_FLAGS
    CMAKE_SHARED_LINKER_FLAGS
    CMAKE_MODULE_LINKER_FLAGS
    CMAKE_EXE_LINKER_FLAGS_DEBUG
    CMAKE_EXE_LINKER_FLAGS_RELEASE
    CMAKE_EXE_LINKER_FLAGS_RELWITHDEBINFO
    CMAKE_EXE_LINKER_FLAGS_MINSIZEREL
    CMAKE_SHARED_LINKER_FLAGS_DEBUG
    CMAKE_SHARED_LINKER_FLAGS_RELEASE
    CMAKE_SHARED_LINKER_FLAGS_RELWITHDEBINFO
    CMAKE_SHARED_LINKER_FLAGS_MINSIZEREL
    CMAKE_MODULE_LINKER_FLAGS_DEBUG
    CMAKE_MODULE_LINKER_FLAGS_RELEASE
    CMAKE_MODULE_LINKER_FLAGS_RELWITHDEBINFO
    CMAKE_MODULE_LINKER_FLAGS_MINSIZEREL
)
    commons_strip_deprecated_apple_undefined_flag(${flag_var})
endforeach()


if(CMAKE_CXX_COMPILER_ID MATCHES "^(Apple)?Clang$")
    if(COMMONS_LIBRARY_TYPE STREQUAL "STATIC")
        set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -fvisibility-inlines-hidden -fvisibility=hidden")
        set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -fvisibility-inlines-hidden -fvisibility=hidden")
        message(STATUS "Using hidden visibility for non-shared library build on Apple Clang.")
    endif()
    # Apple's linker still errors on undefined symbols by default. Avoid
    # passing the now-deprecated explicit "-undefined error" spelling.
    if(NOT APPLE AND NOT EMSCRIPTEN)
        if(NOT CMAKE_EXE_LINKER_FLAGS MATCHES "-Wl,--no-undefined")
            set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -Wl,--no-undefined")
        endif()
        if(NOT CMAKE_MODULE_LINKER_FLAGS MATCHES "-Wl,--no-undefined")
            set(CMAKE_MODULE_LINKER_FLAGS "${CMAKE_MODULE_LINKER_FLAGS} -Wl,--no-undefined")
        endif()
    endif()
    string(STRIP "${CMAKE_EXE_LINKER_FLAGS}" CMAKE_EXE_LINKER_FLAGS)
    string(STRIP "${CMAKE_SHARED_LINKER_FLAGS}" CMAKE_SHARED_LINKER_FLAGS)
    string(STRIP "${CMAKE_MODULE_LINKER_FLAGS}" CMAKE_MODULE_LINKER_FLAGS)
    set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS}" CACHE STRING "Linker flags for executables" FORCE)
    set(CMAKE_SHARED_LINKER_FLAGS "${CMAKE_SHARED_LINKER_FLAGS}" CACHE STRING "Linker flags for shared libraries" FORCE)
    set(CMAKE_MODULE_LINKER_FLAGS
      "${CMAKE_MODULE_LINKER_FLAGS}"
      CACHE STRING "Fail on undefined symbols" FORCE)
endif()


if(${CMAKE_SYSTEM_NAME} MATCHES "Emscripten") #-pthread 
    set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS}  -O3 -s FETCH=1 -s ALLOW_MEMORY_GROWTH=1 -s WASM=1 -s FULL_ES3=1 -s USE_GLFW=3 -s LEGACY_GL_EMULATION=0 -s \"BINARYEN_METHOD='native-wasm'\" -s DISABLE_DEPRECATED_FIND_EVENT_TARGET_BEHAVIOR=1")
    set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -sASYNCIFY -sINITIAL_MEMORY=67108864 -pthread -s PTHREAD_POOL_SIZE=4 -s GL_PREINITIALIZED_CONTEXT=1")
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -O3 -pthread")
    set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -O3 -pthread")
    set(CMAKE_CONFIGURATION_TYPES "Release" FORCE)
    #set(CMAKE_CONFIGURATION_TYPES Debug;Release FORCE)
endif()

if(COMMONS_BUILD_LAYOUT_PREVIEW)
    if(NOT EMSCRIPTEN OR NOT COMMONS_FOR_JS OR NOT COMMONS_BUILD_EXAMPLES)
        message(FATAL_ERROR "The layout preview requires Emscripten, COMMONS_FOR_JS, and COMMONS_BUILD_EXAMPLES.")
    endif()
    add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:-fexceptions>")
    add_link_options(-fexceptions)
endif()

set(ORIGINAL_CXX_FLAGS ${CMAKE_CXX_FLAGS})

if(WIN32)
    set(_trex_opencv_arch "x64")
    if(DEFINED CMAKE_SIZEOF_VOID_P AND CMAKE_SIZEOF_VOID_P EQUAL 4)
        set(_trex_opencv_arch "x86")
    endif()

    set(_trex_opencv_runtime "")
    if(MSVC_VERSION MATCHES "^195[0-9]$")
        set(_trex_opencv_runtime "vc18")
    elseif(MSVC_VERSION MATCHES "^19[34][0-9]$")
        set(_trex_opencv_runtime "vc17")
    elseif(MSVC_VERSION MATCHES "^192[0-9]$")
        set(_trex_opencv_runtime "vc16")
    elseif(MSVC_VERSION MATCHES "^191[0-9]$")
        set(_trex_opencv_runtime "vc15")
    elseif(MSVC_VERSION MATCHES "^1900$")
        set(_trex_opencv_runtime "vc14")
    elseif(CMAKE_GENERATOR MATCHES "Visual Studio ([0-9]+)")
        set(_trex_opencv_runtime "vc${CMAKE_MATCH_1}")
    endif()

    if(NOT _trex_opencv_runtime)
        message(FATAL_ERROR "Could not determine OpenCV runtime for MSVC_VERSION='${MSVC_VERSION}' and generator '${CMAKE_GENERATOR}'.")
    endif()

    set(OpenCV_ARCH "${_trex_opencv_arch}")
    set(OpenCV_RUNTIME "${_trex_opencv_runtime}")
    message(STATUS "OpenCV Windows target: ARCH=${OpenCV_ARCH} RUNTIME=${OpenCV_RUNTIME}")
endif()

if(WIN32)
    set(BUILD_SHARED_LIBS OFF)
    string(REPLACE " " ";" VERSION_LIST ${CMAKE_GENERATOR})
    list(GET VERSION_LIST 2 VSTD_VERSION_MAJOR)
    
    math (EXPR MSVC_TOOLSET_MAJOR "${MSVC_VERSION}/10")
    message(STATUS "CMAKE_GENERATOR_TOOLSET ${MSVC_TOOLSET_MAJOR} ${CMAKE_GENERATOR} ${VSTD_VERSION_MAJOR}")
    
    #if(${MSVC_TOOLSET_MAJOR} LESS 190)
        set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -D_ENABLE_ATOMIC_ALIGNMENT_FIX")
    #endif()
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -D_USE_MATH_DEFINES -DNOMINMAX -DCURL_STATICLIB")
    #set(CMAKE_SHARED_LINKER_FLAGS "${CMAKE_SHARED_LINKER_FLAGS} /DEBUG")
    
    #set(CMAKE_EXE_LINKER_FLAGS_RELEASE "${CMAKE_EXE_LINKER_FLAGS_RELEASE} /OPT:REF /OPT:ICF") #/LTCG")
    #set(CMAKE_EXE_LINKER_FLAGS_RELWITHDEBINFO "${CMAKE_EXE_LINKER_FLAGS_RELWITHDEBINFO} /LTCG")
    #set(CMAKE_STATIC_LINKER_FLAGS_RELWITHDEBINFO "${CMAKE_STATIC_LINKER_FLAGS_RELWITHDEBINFO} /LTCG")
    #set(CMAKE_STATIC_LINKER_FLAGS_RELEASE "${CMAKE_STATIC_LINKER_FLAGS_RELEASE} /LTCG")
    #set(CMAKE_SHARED_LINKER_FLAGS_RELWITHDEBINFO "${CMAKE_SHARED_LINKER_FLAGS_RELWITHDEBINFO} /LTCG")
    #set(CMAKE_SHARED_LINKER_FLAGS_RELEASE "${CMAKE_SHARED_LINKER_FLAGS_RELEASE} /LTCG")

    set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} /O2 /Oi /Oy /Ot /Ob2 /Gy /GF")
    set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} /bigobj")
    set(CMAKE_CXX_FLAGS_RELWITHDEBINFO "${CMAKE_CXX_FLAGS_RELWITHDEBINFO} /bigobj /O2 /Oi /Oy /Ot /Ob2 /Zi")
    
    set(CMAKE_C_FLAGS_RELEASE "${CMAKE_C_FLAGS_RELEASE} /O2 /Oi /Oy /Ot /Ob2 /Gy /GF")
    set(CMAKE_C_FLAGS_DEBUG "${CMAKE_C_FLAGS_DEBUG} /bigobj")
    set(CMAKE_C_FLAGS_RELWITHDEBINFO "${CMAKE_C_FLAGS_RELWITHDEBINFO} /bigobj /O2 /Oi /Oy /Ot /Ob2 /Zi")
    
    set(GLEW_STATIC ON)
else()
    set(BUILD_SHARED_LIBS OFF)
endif()

message(STATUS "ORIGINAL_CXX_FLAGS=${ORIGINAL_CXX_FLAGS}")

add_library(Commons::X11 INTERFACE IMPORTED GLOBAL)
if(UNIX AND NOT APPLE AND NOT COMMONS_FOR_JS)
    message(STATUS "Finding X11...")
    find_package(X11 REQUIRED)
    target_link_libraries(Commons::X11 INTERFACE X11::X11 ${X11_LIBRARIES} dl)
    
    message(STATUS "X11_LIBRARIES: ${X11_LIBRARIES} ${X11_xcb_FOUND} DIRS:${X11_LIBRARY_DIRS} CFLAGS:${X11_CFLAGS}")
    link_directories(${X11_LIBRARY_DIRS})
    include_directories(${X11_INCLUDE_DIRS})
endif()

add_library(Commons::OpenGL INTERFACE IMPORTED GLOBAL)
set(CMN_FOUND_OPENGL false)
if(COMMONS_FOR_JS)
    target_link_libraries(Commons::OpenGL INTERFACE GL glfw3)
endif()

if((COMMONS_BUILD_GLFW OR UNIX) AND NOT COMMONS_FOR_JS)
    if(WIN32)
        find_package(OpenGL REQUIRED)
        target_link_libraries(Commons::OpenGL INTERFACE OpenGL::GL)
        message(STATUS "OpenGL library ${OPENGL_LIBRARY}")
        include_directories(${OPENGL_INCLUDE_DIR})
        set(CMN_FOUND_OPENGL true)

        target_include_directories(Commons::OpenGL INTERFACE
          "$<BUILD_INTERFACE:${OPENGL_INCLUDE_DIR}>"
          #"$<INSTALL_INTERFACE:${INSTALL_DIR}/lib>"
        )
        set_target_properties(Commons::OpenGL PROPERTIES
          IMPORTED_LOCATION "${OPENGL_LIBRARY}"
          INTERFACE_INCLUDE_DIRECTORIES "${OPENGL_INCLUDE_DIR}"
          #INTERFACE_LINK_DIRECTORIES "${INSTALL_DIR}/lib"
        )
    elseif(UNIX AND NOT APPLE)
        find_package(OpenGL REQUIRED)
        target_link_libraries(Commons::OpenGL INTERFACE OpenGL::GL)
        SET(OPENGL_LIBRARY OpenGL::GL)
        message(STATUS "OpenGL library ${OPENGL_LIBRARY}")
        include_directories(${OPENGL_INCLUDE_DIR})
        set(CMN_FOUND_OPENGL true)
    else()
        if(COMMONS_WITH_OPENGL)
            find_library(OPENGL_LIBRARY OpenGL)
            target_link_libraries(Commons::OpenGL INTERFACE ${OPENGL_LIBRARY})
            set(CMN_FOUND_OPENGL true)
        else()
            set(CMN_FOUND_OPENGL false)
        endif()
    endif()
elseif(NOT COMMONS_FOR_JS)
    find_package(OpenGL REQUIRED)
    target_link_libraries(Commons::OpenGL INTERFACE OpenGL::GL)
    message(STATUS "OpenGL library ${OPENGL_LIBRARY}")
    include_directories(${OPENGL_INCLUDE_DIR})
    set(CMN_FOUND_OPENGL true)
endif()

if(APPLE)
    foreach(flag_var CMAKE_EXE_LINKER_FLAGS CMAKE_SHARED_LINKER_FLAGS CMAKE_MODULE_LINKER_FLAGS)
        set(${flag_var} "${${flag_var}} -framework IOKit -framework CoreFoundation -framework CoreGraphics -framework CoreVideo -framework OpenCL -framework Cocoa -framework AppKit -framework AVKit -framework AVFoundation -framework CoreMedia -framework QuartzCore -framework Accelerate")
    endforeach()
    
    find_library(COCOA_LIBRARY Cocoa)
    find_library(IOKIT_LIBRARY IOKit)
    find_library(COREVIDEO_LIBRARY CoreVideo)
    
    if(CMAKE_OSX_SYSROOT AND NOT ${CMAKE_OSX_SYSROOT} STREQUAL "")
        find_library(METALKIT_LIBRARY MetalKit ${CMAKE_OSX_SYSROOT}/System/Library/Frameworks NO_DEFAULT_PATH NO_CMAKE_SYSTEM_PATH)
        find_library(METAL_LIBRARY Metal ${CMAKE_OSX_SYSROOT}/System/Library/Frameworks NO_DEFAULT_PATH NO_CMAKE_SYSTEM_PATH)
        message(STATUS "CMAKE_OSX_SYSROOT: ${CMAKE_OSX_SYSROOT}/System/Library/Frameworks NO_DEFAULT_PATH")
    else()
        find_library(METALKIT_LIBRARY MetalKit)
        find_library(METAL_LIBRARY Metal)
        message(STATUS "Trying to find Metal in default paths.")
    endif()
    
    find_library(QUARTZ_LIBRARY QuartzCore)
    if(COMMONS_WITH_OPENGL)
        set(EXTRA_LIBS Commons::GLAD Commons::IMGUI Commons::OpenGL)
    else()
        set(EXTRA_LIBS Commons::IMGUI)
    endif()
    set(EXTRA_LIBS
        ${EXTRA_LIBS}
        ${COCOA_LIBRARY}
        ${IOKIT_LIBRARY}
        ${COREVIDEO_LIBRARY}
        ${QUARTZ_LIBRARY}
    )
    
    if(NOT METAL_LIBRARY)
        message(STATUS "Did not find metal")
        
    else()
        message(STATUS "Did find metal")
        set(EXTRA_LIBS ${EXTRA_LIBS}
            ${METALKIT_LIBRARY}
            ${METAL_LIBRARY}
        )
        foreach(flag_var CMAKE_EXE_LINKER_FLAGS CMAKE_SHARED_LINKER_FLAGS CMAKE_MODULE_LINKER_FLAGS)
            set(${flag_var} "${${flag_var}} -framework Metal")
        endforeach()
    endif()
    
    #message(STATUS "Mac extra libs: ${EXTRA_LIBS}")
    target_link_libraries(Commons::OpenGL INTERFACE ${EXTRA_LIBS})

else()
    if(COMMONS_WITH_OPENGL)
        set(EXTRA_LIBS Commons::GLAD Commons::IMGUI Commons::OpenGL)
    else()
        set(EXTRA_LIBS Commons::IMGUI)
    endif()
endif(APPLE)

if (${CMAKE_SYSTEM_NAME} MATCHES "Emscripten")
else()

set(COMMONS_CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE}")
set(COMMONS_CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -DTT_DEBUG_ENABLED")

# Set output paths
set(PROJECT_BINARY_DIR ${CMAKE_CURRENT_BINARY_DIR})
set(LIBRARY_OUTPUT_PATH ${PROJECT_BINARY_DIR})
set(EXECUTABLE_OUTPUT_PATH ${PROJECT_BINARY_DIR})
set(CMAKE_MODULE_PATH "${CMAKE_MODULE_PATH};${CMAKE_CURRENT_SOURCE_DIR}/cmake" )
endif()


if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE "Release")
endif()

if(COMMONS_CONDA_PACKAGE_INSTALL)
    set(COMMONS_CMAKE_BUILD_TYPE Release)
else()
    if(APPLE)
        set(COMMONS_CMAKE_BUILD_TYPE $<$<CONFIG:Debug>:Release>$<$<CONFIG:Release>:Debug>)
    else()
        set(COMMONS_CMAKE_BUILD_TYPE $<IF:$<CONFIG:Debug>,Debug,Release>)
    endif()
endif()

if(COMMONS_FOR_JS)
    set(COMMONS_CMAKE_BUILD_TYPE Release)
endif()

#if(${CMAKE_BUILD_TYPE} STREQUAL "Debug")
if (${CMAKE_SYSTEM_NAME} MATCHES "Emscripten")
    message(STATUS "Not adding any options.")
elseif(CMAKE_CXX_COMPILER_ID MATCHES "^(Apple)?Clang$")
    #if(TREX_CONDA_PACKAGE_INSTALL)
        set(M1OPTIONS "")
    #else
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "arm64")
        set(M1OPTIONS "-mcpu=apple-m1")
    elseif(NOT TREX_CONDA_PACKAGE_INSTALL)
        set(M1OPTIONS "-march=native")
    endif()
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64")
        set(M1OPTIONS "")
    endif()

    set(TREX_WARNING_FLAGS "-Wmove -Werror=return-stack-address") #-Wthread-safety")

    set(COMMONS_RELEASE_LTO_FLAG "-flto")
    if(APPLE AND COMMONS_ENABLE_MODULES)
        set(COMMONS_RELEASE_LTO_FLAG "-fno-lto")
    endif()

    set(C_SANITIZE_OPTIONS "")
    set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -O0 -g ${C_SANITIZE_OPTIONS} -fno-lto")
    set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} ${M1OPTIONS} -O3 ${COMMONS_RELEASE_LTO_FLAG} -ffunction-sections -fdata-sections ${TREX_WARNING_FLAGS}")
    set(CMAKE_CXX_FLAGS_RELWITHDEBINFO "${CMAKE_CXX_FLAGS_RELWITHDEBINFO} ${M1OPTIONS} -O3 -g3 -gdwarf-5 -fno-omit-frame-pointer -fno-inline -fno-inline-functions -fno-lto -ffunction-sections -fdata-sections ${TREX_WARNING_FLAGS}")
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wno-c++98-compat-pedantic -Wall -Wextra -pedantic ${TREX_WARNING_FLAGS}")
    
    set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -Werror=return-stack-address")
    set(CMAKE_C_FLAGS_DEBUG "${CMAKE_C_FLAGS_DEBUG} -O0 -g")
    set(CMAKE_C_FLAGS_RELEASE "${CMAKE_C_FLAGS_RELEASE} ${M1OPTIONS} -O3 ${COMMONS_RELEASE_LTO_FLAG} -ffunction-sections -fdata-sections ${TREX_WARNING_FLAGS}")
    set(CMAKE_C_FLAGS_RELWITHDEBINFO "${CMAKE_C_FLAGS_RELWITHDEBINFO} ${M1OPTIONS} -O3 -g ${C_SANITIZE_OPTIONS} -fno-omit-frame-pointer -ffunction-sections -fdata-sections")
    set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -Wno-c++98-compat-pedantic")
    message(STATUS "Apple Silicon: ${CMAKE_SYSTEM_PROCESSOR} -> ${M1OPTIONS}")
    
    set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -Wno-nullability-extension")
    set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -Wno-nullability-extension")
    set(CMAKE_EXE_LINKER_FLAGS_DEBUG "${CMAKE_EXE_LINKER_FLAGS_DEBUG}")
    set(COMMONS_APPLE_DEAD_STRIP_LINK_FLAGS "-Wl,-dead_strip_dylibs -Wl,-dead_strip")
    set(CMAKE_EXE_LINKER_FLAGS_RELWITHDEBINFO "${CMAKE_EXE_LINKER_FLAGS_RELWITHDEBINFO} ${COMMONS_APPLE_DEAD_STRIP_LINK_FLAGS}")
    set(CMAKE_EXE_LINKER_FLAGS_RELEASE "${CMAKE_EXE_LINKER_FLAGS_RELEASE} ${COMMONS_APPLE_DEAD_STRIP_LINK_FLAGS}")
    set(CMAKE_SHARED_LINKER_FLAGS_RELWITHDEBINFO "${CMAKE_SHARED_LINKER_FLAGS_RELWITHDEBINFO} ${COMMONS_APPLE_DEAD_STRIP_LINK_FLAGS}")
    set(CMAKE_SHARED_LINKER_FLAGS_RELEASE "${CMAKE_SHARED_LINKER_FLAGS_RELEASE} ${COMMONS_APPLE_DEAD_STRIP_LINK_FLAGS}")
    set(CMAKE_MODULE_LINKER_FLAGS_RELWITHDEBINFO "${CMAKE_MODULE_LINKER_FLAGS_RELWITHDEBINFO} ${COMMONS_APPLE_DEAD_STRIP_LINK_FLAGS}")
    set(CMAKE_MODULE_LINKER_FLAGS_RELEASE "${CMAKE_MODULE_LINKER_FLAGS_RELEASE} ${COMMONS_APPLE_DEAD_STRIP_LINK_FLAGS}")
elseif(MSVC)
else()
    message(STATUS "***** compiler ID ${CMAKE_CXX_COMPILER_ID}")
    set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -Wno-unknown-pragmas")
    set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
endif()

if(CMAKE_COMPILER_IS_GNUCXX)
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Werror=return-local-addr -Wno-stringop-overflow")
    if(COMMONS_BUILD_OPENCV)
        set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -static-libstdc++")
    endif()
    set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -pedantic -Wall -Wextra -Wno-long-long -ggdb -DOM_DEBUG -O0 -no-pie")
    set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -O3 -g0 -no-pie -ffunction-sections -fdata-sections")
    set(CMAKE_CXX_FLAGS_RELWITHDEBINFO "${CMAKE_CXX_FLAGS_RELWITHDEBINFO} -O2 -ggdb -no-pie -ffunction-sections -fdata-sections")
    set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -no-pie -fPIC -Werror=return-local-addr")
    set(CMAKE_C_FLAGS_RELEASE "${CMAKE_C_FLAGS_RELEASE} -O3 -g0 -ffunction-sections -fdata-sections")
    set(CMAKE_C_FLAGS_RELWITHDEBINFO "${CMAKE_C_FLAGS_RELWITHDEBINFO} -O2 -ggdb -ffunction-sections -fdata-sections")
    set(CMAKE_C_FLAGS_DEBUG "${CMAKE_C_FLAGS_DEBUG} -pedantic -Wall -Wextra -Wno-long-long -ggdb -DOM_DEBUG -O0")

    set(COMMONS_GNU_DEAD_STRIP_LINK_FLAGS "-Wl,--gc-sections")
    set(CMAKE_EXE_LINKER_FLAGS_RELEASE "${CMAKE_EXE_LINKER_FLAGS_RELEASE} ${COMMONS_GNU_DEAD_STRIP_LINK_FLAGS}")
    set(CMAKE_EXE_LINKER_FLAGS_RELWITHDEBINFO "${CMAKE_EXE_LINKER_FLAGS_RELWITHDEBINFO} ${COMMONS_GNU_DEAD_STRIP_LINK_FLAGS}")
    set(CMAKE_SHARED_LINKER_FLAGS_RELEASE "${CMAKE_SHARED_LINKER_FLAGS_RELEASE} ${COMMONS_GNU_DEAD_STRIP_LINK_FLAGS}")
    set(CMAKE_SHARED_LINKER_FLAGS_RELWITHDEBINFO "${CMAKE_SHARED_LINKER_FLAGS_RELWITHDEBINFO} ${COMMONS_GNU_DEAD_STRIP_LINK_FLAGS}")
    set(CMAKE_MODULE_LINKER_FLAGS_RELEASE "${CMAKE_MODULE_LINKER_FLAGS_RELEASE} ${COMMONS_GNU_DEAD_STRIP_LINK_FLAGS}")
    set(CMAKE_MODULE_LINKER_FLAGS_RELWITHDEBINFO "${CMAKE_MODULE_LINKER_FLAGS_RELWITHDEBINFO} ${COMMONS_GNU_DEAD_STRIP_LINK_FLAGS}")
endif()

set(CMAKE_CXX_FLAGS_RELWITHDEBINFO "${CMAKE_CXX_FLAGS_RELWITHDEBINFO} -DRELWITHDEBINFO")

if(XCODE)
    set(CMAKE_XCODE_ATTRIBUTE_PARALLELIZE_BUILD "YES")
    set(CMAKE_XCODE_ATTRIBUTE_CLANG_CXX_LANGUAGE_STANDARD "c++23")
    #set(CMAKE_XCODE_ATTRIBUTE_CLANG_CXX_LIBRARY "libc++")
    set(CMAKE_XCODE_ATTRIBUTE_DEAD_CODE_STRIPPING "$<IF:$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>>,YES,NO>")
    set(CMAKE_XCODE_ATTRIBUTE_ENABLE_TESTABILITY "$<IF:$<CONFIG:Debug>,YES,NO>")
    
    set(CMAKE_XCODE_ATTRIBUTE_GCC_WARN_ABOUT_RETURN_TYPE "YES")
    set(CMAKE_XCODE_ATTRIBUTE_GCC_WARN_ABOUT_MISSING_NEWLINE "YES")
    set(CMAKE_XCODE_ATTRIBUTE_GCC_WARN_UNUSED_VALUE "YES")
    set(CMAKE_XCODE_ATTRIBUTE_GCC_WARN_UNUSED_VARIABLE "YES")
    set(CMAKE_XCODE_ATTRIBUTE_GCC_WARN_SIGN_COMPARE "YES")
    set(CMAKE_XCODE_ATTRIBUTE_GCC_WARN_UNUSED_FUNCTION "YES")
    set(CMAKE_XCODE_ATTRIBUTE_GCC_WARN_INITIALIZER_NOT_FULLY_BRACKETED "YES")
    set(CMAKE_XCODE_ATTRIBUTE_GCC_WARN_HIDDEN_VIRTUAL_FUNCTIONS "YES")
    set(CMAKE_XCODE_ATTRIBUTE_GCC_WARN_UNINITIALIZED_AUTOS "YES")
    set(CMAKE_XCODE_ATTRIBUTE_GCC_NO_COMMON_BLOCKS "YES")
    set(CMAKE_XCODE_ATTRIBUTE_GCC_WARN_64_TO_32_BIT_CONVERSION "YES")
    set(CMAKE_XCODE_ATTRIBUTE_GCC_WARN_UNDECLARED_SELECTOR "YES")
    set(CMAKE_XCODE_ATTRIBUTE_ENABLE_STRICT_OBJC_MSGSEND "YES")
    set(CMAKE_XCODE_ATTRIBUTE_CLANG_WARN_BLOCK_CAPTURE_AUTORELEASING "YES")
    set(CMAKE_XCODE_ATTRIBUTE_CLANG_WARN_BOOL_CONVERSION "YES")
    set(CMAKE_XCODE_ATTRIBUTE_CLANG_WARN_COMMA "YES")
    set(CMAKE_XCODE_ATTRIBUTE_CLANG_WARN_DEPRECATED_OBJC_IMPLEMENTATIONS "YES")
    set(CMAKE_XCODE_ATTRIBUTE_CLANG_WARN_EMPTY_BODY "YES")
    set(CMAKE_XCODE_ATTRIBUTE_CLANG_WARN_SUSPICIOUS_MOVE "YES")
    set(CMAKE_XCODE_ATTRIBUTE_CLANG_WARN_INFINITE_RECURSION "YES")
    set(CMAKE_XCODE_ATTRIBUTE_CLANG_WARN_ASSIGN_ENUM "YES")
    set(CMAKE_XCODE_ATTRIBUTE_CLANG_TIDY_BUGPRONE_REDUNDANT_BRANCH_CONDITION "YES")
    set(CMAKE_XCODE_ATTRIBUTE_CLANG_TIDY_MISC_REDUNDANT_EXPRESSION "YES")
    set(CMAKE_XCODE_ATTRIBUTE_CLANG_WARN_MISSING_FIELD_INITIALIZERS "YES")
    set(CMAKE_XCODE_ATTRIBUTE_CLANG_WARN_SUSPICIOUS_IMPLICIT_CONVERSION "NO")
    set(CMAKE_XCODE_ATTRIBUTE_CLANG_WARN_UNREACHABLE_CODE "YES")
    set(CMAKE_XCODE_ATTRIBUTE_CLANG_WARN__DUPLICATE_METHOD_MATCH "YES")
    set(CMAKE_XCODE_ATTRIBUTE_CLANG_WARN__DUPLICATE_METHOD "YES")
    set(CMAKE_XCODE_ATTRIBUTE_CLANG_WARN_ENUM_CONVERSION "YES")
    set(CMAKE_XCODE_ATTRIBUTE_CLANG_WARN_INT_CONVERSION "YES")
    set(CMAKE_XCODE_ATTRIBUTE_CLANG_WARN_CONSTANT_CONVERSION "YES")
    set(CMAKE_XCODE_ATTRIBUTE_CLANG_WARN_NON_LITERAL_NULL_CONVERSION "YES")
    set(CMAKE_XCODE_ATTRIBUTE_CLANG_WARN_OBJC_IMPLICIT_RETAIN_SELF "YES")
    set(CMAKE_XCODE_ATTRIBUTE_CLANG_WARN_OBJC_LITERAL_CONVERSION "YES")
    set(CMAKE_XCODE_ATTRIBUTE_CLANG_WARN_QUOTED_INCLUDE_IN_FRAMEWORK_HEADER "YES")
    set(CMAKE_XCODE_ATTRIBUTE_CLANG_WARN_RANGE_LOOP_ANALYSIS "YES")
    set(CMAKE_XCODE_ATTRIBUTE_CLANG_WARN_STRICT_PROTOTYPES "YES")
    set(CMAKE_XCODE_ATTRIBUTE_GCC_WARN_NON_VIRTUAL_DESTRUCTOR "YES")
endif()

#~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
#    FINDING      P Y T H O N
#~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

if(EMSCRIPTEN AND NOT COMMONS_NO_PYTHON)
    # The interpreter runs generators on the build host. Only target headers and
    # libpython may enter a Wasm compile or link command.
    find_package(Python 3.11 EXACT COMPONENTS Development REQUIRED)
    get_filename_component(python_libdir "${Python_LIBRARY}" DIRECTORY)
    target_link_libraries(Python::Python INTERFACE "${python_libdir}/libmpdec.a" "${python_libdir}/libexpat.a" "${python_libdir}/libffi.a")
    target_link_options(Python::Python INTERFACE -sUSE_BZIP2 -sUSE_ZLIB)
    set(PYTHON_EXECUTABLE "${Python_EXECUTABLE}")
    set(PYTHON_LIBRARY "${Python_LIBRARIES}")
elseif(NOT COMMONS_NO_PYTHON)
    #if(CONDA_PREFIX AND NOT Python_ROOT_DIR)
        message(STATUS "Using conda prefix = ${CONDA_PREFIX} to find Python.")
        set(Python_ROOT_DIR "${CONDA_PREFIX}")
        set(Python_DIR "${CONDA_PREFIX}")
        message(STATUS "Set conda prefix ${Python_DIR} (exec ${Python_EXECUTABLE} vs. ${PYTHON_EXECUTABLE})")
    #endif()

    if(CONDA_PREFIX)
        set(Python_ROOT_DIR ${CONDA_PREFIX})
    endif()
    set(Python_FIND_STRATEGY LOCATION)
    unset(Python_USE_STATIC_LIBS)
    find_package(Python 3.6 COMPONENTS Interpreter Development REQUIRED)

    message(STATUS "After find PYTHON: ${Python_FOUND}")
    message(STATUS "PYTHON: ${Python_LIBRARIES}")
    message(STATUS "PYTHON: ${Python_EXECUTABLE}")

    set(PYTHON_EXECUTABLE "${Python_EXECUTABLE}")
    set(PYTHON_LIBRARY "${Python_LIBRARIES}")
endif()

set(COMMONS_subproject_CMAKE_ARGS "")

# Detect compiler and set flags to disable all warnings
set(disable_warnings_flags "")
if ("${CMAKE_CXX_COMPILER_ID}" STREQUAL "GNU")
    # GCC specific flags to disable all warnings
    set(disable_warnings_flags "-w")
elseif ("${CMAKE_CXX_COMPILER_ID}" MATCHES "Clang")
    # Clang specific flags to disable all warnings
    set(disable_warnings_flags "-w")
elseif ("${CMAKE_CXX_COMPILER_ID}" STREQUAL "MSVC")
    # MSVC specific flags to disable all warnings
    set(disable_warnings_flags "/W0")
endif()

set(ORIGINAL_CXX_FLAGS "${ORIGINAL_CXX_FLAGS} ${disable_warnings_flags}")
set(ORIGINAL_C_FLAGS "${CMAKE_C_FLAGS} ${disable_warnings_flags}")
message(STATUS "ORIGINAL_CXX_FLAGS=${ORIGINAL_CXX_FLAGS}")
message(STATUS "ORIGINAL_C_FLAGS=${ORIGINAL_C_FLAGS}")

set(COMMONS_SUBPROJECT_CXX_FLAGS "${ORIGINAL_CXX_FLAGS}")
set(COMMONS_SUBPROJECT_C_FLAGS "${ORIGINAL_C_FLAGS}")
if(CONDA_PREFIX)
    string(REPLACE "-isystem ${CONDA_PREFIX}/include" "" COMMONS_SUBPROJECT_CXX_FLAGS "${COMMONS_SUBPROJECT_CXX_FLAGS}")
    string(REPLACE "-isystem ${CONDA_PREFIX}/include" "" COMMONS_SUBPROJECT_C_FLAGS "${COMMONS_SUBPROJECT_C_FLAGS}")
    string(STRIP "${COMMONS_SUBPROJECT_CXX_FLAGS}" COMMONS_SUBPROJECT_CXX_FLAGS)
    string(STRIP "${COMMONS_SUBPROJECT_C_FLAGS}" COMMONS_SUBPROJECT_C_FLAGS)
endif()

SET(COMMONS_subproject_CMAKE_ARGS ${COMMONS_subproject_CMAKE_ARGS}
    -DCMAKE_POLICY_VERSION_MINIMUM=3.10
    -DCMAKE_SYSTEM_PROCESSOR=${CMAKE_SYSTEM_PROCESSOR}
    -DCMAKE_TOOLCHAIN_FILE:PATH=${CMAKE_TOOLCHAIN_FILE}
    -DCMAKE_CXX_COMPILER:FILEPATH=${CMAKE_CXX_COMPILER}
    -DCMAKE_C_COMPILER:FILEPATH=${CMAKE_C_COMPILER}
    -DCMAKE_C_FLAGS:STRING=${COMMONS_SUBPROJECT_C_FLAGS}
    -DCMAKE_C_FLAGS_RELEASE:STRING=${CMAKE_C_FLAGS_RELEASE}
    -DCMAKE_C_FLAGS_RELWITHDEBINFO:STRING=${CMAKE_C_FLAGS_RELWITHDEBINFO}
    -DCMAKE_C_FLAGS_DEBUG:STRING=${CMAKE_C_FLAGS_DEBUG}
    #-DCMAKE_CXX_FLAGS=${CMAKE_CXX_FLAGS}
    -DCMAKE_CXX_STANDARD=${CMAKE_CXX_STANDARD}
    -DCMAKE_CXX_FLAGS=${COMMONS_SUBPROJECT_CXX_FLAGS}
    -DCMAKE_CXX_FLAGS_DEBUG=${CMAKE_CXX_FLAGS_DEBUG}
    -DCMAKE_CXX_FLAGS_RELEASE=${CMAKE_CXX_FLAGS_RELEASE}
    -DCMAKE_CXX_FLAGS_RELWITHDEBINFO=${CMAKE_CXX_FLAGS_RELWITHDEBINFO}
    -DCMAKE_INSTALL_PREFIX:PATH=<INSTALL_DIR>
    -DCMAKE_PREFIX_PATH:PATH=${CMAKE_PREFIX_PATH}
    -DBUILD_SHARED_LIBS=OFF 
    -DSKIP_INSTALL_FILES=1
    -DCMAKE_EXE_LINKER_FLAGS=${CMAKE_EXE_LINKER_FLAGS}
    -DCMAKE_EXE_LINKER_FLAGS_DEBUG=${CMAKE_EXE_LINKER_FLAGS_DEBUG}
    -DCMAKE_EXE_LINKER_FLAGS_RELWITHDEBINFO=${CMAKE_EXE_LINKER_FLAGS_RELWITHDEBINFO}
    -DPYTHON_INCLUDE_DIR:PATH=${PYTHON_INCLUDE_DIR}
    -DPYTHON_LIBRARY:PATH=${PYTHON_LIBRARY}
    -DPYTHON_EXECUTABLE:FILEPATH=${PYTHON_EXECUTABLE}
    -DPython_ROOT_DIR:FILEPATH=${Python_ROOT_DIR}
    -DPython_FIND_STRATEGY=LOCATION
    -DCMAKE_OSX_ARCHITECTURES=${CMAKE_OSX_ARCHITECTURES}
)

if(MSVC)
    # Keep ExternalProject dependencies on the same runtime selected by TRex
    # (/MT for all-custom builds, /MD when any provider is external).
    list(APPEND COMMONS_subproject_CMAKE_ARGS
        "-DCMAKE_POLICY_DEFAULT_CMP0091:STRING=NEW"
        "-DCMAKE_MSVC_RUNTIME_LIBRARY:STRING=${CMAKE_MSVC_RUNTIME_LIBRARY}"
    )
endif()

if(APPLE)
    set(COMMONS_subproject_CMAKE_ARGS ${COMMONS_subproject_CMAKE_ARGS}
        -DCMAKE_OSX_SYSROOT=${CMAKE_OSX_SYSROOT}
        -DCMAKE_OSX_ARCHITECTURES=${CMAKE_OSX_ARCHITECTURES}
        -DCMAKE_OSX_DEPLOYMENT_TARGET=${CMAKE_OSX_DEPLOYMENT_TARGET}
        -DCMAKE_BUILD_TYPE=${CMAKE_BUILD_TYPE}
        -DCMAKE_THREAD_LIBS_INIT="-lpthread"
        -DCMAKE_HAVE_THREADS_LIBRARY=1
        -DCMAKE_USE_WIN32_THREADS_INIT=0
        -DCMAKE_USE_PTHREADS_INIT=1
        -DTHREADS_PREFER_PTHREAD_FLAG=ON
        -DHAVE_FSEEKO=1
        -DHAVE_FTELLO=1
        )
else()
    set(COMMONS_subproject_CMAKE_ARGS ${COMMONS_subproject_CMAKE_ARGS} -DCMAKE_BUILD_TYPE=${CMAKE_BUILD_TYPE})
endif()

message(STATUS "CMAKE_OSX_DEPLOYMENT_TARGET = ${CMAKE_OSX_DEPLOYMENT_TARGET}")
message(STATUS "MACOSX_DEPLOYMENT_TARGET = $ENV{MACOSX_DEPLOYMENT_TARGET}")

#if(NOT APPLE AND NOT COMMONS_NO_PYTHON)
#    set(PY_VERSION "3.6")
#    find_package(PythonLibs ${PY_VERSION} REQUIRED)
#    find_package(PythonInterp ${PY_VERSION} REQUIRED)
#    include_directories(${PYTHON_INCLUDE_DIRS})

#    message(STATUS "${PYTHON_INCLUDE_DIRS} ${PYTHON_LIBRARIES} ${PYTHON_VERSION_MAJOR}.${PYTHON_VERSION_MINOR}")
#    message(STATUS "Using python version ${PYTHON_EXECUTABLE}")
#endif()

if (DEFINED TRACKER_GLOBAL_THREADS)
    ADD_DEFINITIONS(-DTRACKER_GLOBAL_THREADS=${TRACKER_GLOBAL_THREADS})
endif()
#ADD_DEFINITIONS(-DCV_STATIC_ANALYSIS=0)

set(CMAKE_MODULE_PATH "${CMAKE_MODULE_PATH};${CMAKE_CURRENT_SOURCE_DIR}/src/commons/CMakeModules" )

set(dialogs_git_tag 1b2bcc28b6cf78be514905f7932886e62303c347)
set(dialogs_update_disconnected 1)
if(EMSCRIPTEN)
    set(dialogs_git_tag e381b1fa18696f7c12f36661340ca7531031a590)
    set(dialogs_update_disconnected 0)
endif()
FetchContent_Declare(
    dialogs
    GIT_REPOSITORY https://github.com/mooch443/portable-file-dialogs.git
    GIT_TAG ${dialogs_git_tag}
    GIT_PROGRESS TRUE
    UPDATE_DISCONNECTED ${dialogs_update_disconnected}
)

FetchContent_MakeAvailable(dialogs)

#~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
#    BUILDING      JSON
#~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

include(FetchContent)

#FetchContent_Declare(json URL https://github.com/nlohmann/json/releases/download/v3.11.2/json.tar.xz)
#FetchContent_MakeAvailable(json)
set(glaze_PATH ${CMAKE_BINARY_DIR}/_deps/glaze)
#if(WIN32)
#    set(glaze_PATCH_COMMAND git apply --ignore-whitespace "${CMAKE_CURRENT_SOURCE_DIR}/glaze_patch.diff")
#else()
#    set(glaze_PATCH_COMMAND patch -N -s -d ${glaze_PATH}/ -p1 -i  "${CMAKE_CURRENT_SOURCE_DIR}/glaze_patch.diff" || echo 1)
#endif()

FetchContent_Declare(
  glaze
  GIT_REPOSITORY https://github.com/stephenberry/glaze.git
  GIT_TAG v9.0.0
  GIT_SHALLOW TRUE
  GIT_PROGRESS TRUE
  SOURCE_DIR ${glaze_PATH}
  #PATCH_COMMAND ${glaze_PATCH_COMMAND}
  UPDATE_DISCONNECTED 1
)

# commons exports Glaze as a public dependency.
set(glaze_INSTALL ON)
FetchContent_MakeAvailable(glaze)

#~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
#    BUILDING      G L A D
#~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

add_library (Commons::GLAD INTERFACE IMPORTED GLOBAL)
if(COMMONS_WITH_OPENGL AND NOT COMMONS_FOR_JS)
    # glad
    if(CMN_USE_OPENGL2)
        set(GLAD_PROFILE "compatibility")
        set(GLAD_API "gl=2.0")
    else()
        set(GLAD_PROFILE "core")
        set(GLAD_API "gl=3.2")
    endif()
    set(gladex_PATCH_COMMAND
        ${CMAKE_COMMAND}
            -DGLADEX_SOURCE_DIR=<SOURCE_DIR>
            -P "${CMAKE_CURRENT_SOURCE_DIR}/gladex_patch.cmake"
    )
    ExternalProject_Add(gladex PREFIX gladex
        GIT_REPOSITORY https://github.com/mooch443/glad.git
        GIT_TAG v0.1.36
        GIT_SHALLOW TRUE
        GIT_PROGRESS TRUE
        CMAKE_ARGS
            ${COMMONS_subproject_CMAKE_ARGS}
            -DCMAKE_INSTALL_PREFIX=<INSTALL_DIR>
            -DGLAD_PROFILE=${GLAD_PROFILE}
            -DGLAD_API=${GLAD_API}
            -DGLAD_INSTALL=ON
            -DGLAD_REPRODUCIBLE=ON
        PATCH_COMMAND ${gladex_PATCH_COMMAND}
        UPDATE_COMMAND ""
    )

    ExternalProject_Get_Property(gladex INSTALL_DIR)
    include_directories(${INSTALL_DIR}/include)
    link_directories(${INSTALL_DIR}/lib)
    set(GLAD_INSTALL_DIR ${INSTALL_DIR})
    message(STATUS "glad: ${INSTALL_DIR}")

    file(MAKE_DIRECTORY ${INSTALL_DIR}/include)
        add_dependencies(Commons::GLAD gladex)
    target_link_libraries(Commons::GLAD INTERFACE glad)
    target_include_directories(Commons::GLAD INTERFACE
      "$<BUILD_INTERFACE:${INSTALL_DIR}/include>"
      "$<INSTALL_INTERFACE:${INSTALL_DIR}/lib>"
    )
    set_target_properties(Commons::GLAD PROPERTIES
      IMPORTED_LOCATION "glad"
      INTERFACE_INCLUDE_DIRECTORIES "${INSTALL_DIR}/include"
      INTERFACE_LINK_DIRECTORIES "${INSTALL_DIR}/lib"
    )
endif()

#~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
#    BUILDING      G L F W
#~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

add_library (Commons::GLFW INTERFACE IMPORTED GLOBAL)

if(NOT COMMONS_BUILD_GLFW OR COMMONS_FOR_JS)
    find_package(GLFW)
    if(NOT GLFW_FOUND)
        message(STATUS "Cannot find GLFW. Trying to build it instead.")
        set(COMMONS_BUILD_GLFW ON CACHE BOOL "" FORCE)
    else()
        target_link_libraries (Commons::GLFW INTERFACE ${GLFW_LIBRARY})
        include_directories(${GLFW_INCLUDE_DIR})
        
        get_filename_component(GLFW_DIR ${GLFW_LIBRARY} DIRECTORY)
        get_filename_component(GLFW_LIBRARY ${GLFW_LIBRARY} NAME)
        message(STATUS "Linking GLFW: ${GLFW_LIBRARY} includes: ${GLFW_INCLUDE_DIR} dir: ${GLFW_DIR}")
        
        target_link_directories(Commons::GLFW INTERFACE ${GLFW_DIR})

        set_target_properties(Commons::GLFW PROPERTIES
          IMPORTED_LOCATION "${GLFW_LIBRARY}"
          INTERFACE_INCLUDE_DIRECTORIES "${GLFW_INCLUDE_DIR}"
        )
    endif()
endif()

if(COMMONS_BUILD_GLFW  AND NOT COMMONS_FOR_JS)
    set(GLFW_add_flags "")
    if(WIN32)
        if(CMAKE_MSVC_RUNTIME_LIBRARY MATCHES "DLL")
            set(_commons_glfw_shared_runtime ON)
        else()
            set(_commons_glfw_shared_runtime OFF)
        endif()
        list(APPEND GLFW_add_flags
            "-DCMAKE_MSVC_RUNTIME_LIBRARY:STRING=${CMAKE_MSVC_RUNTIME_LIBRARY}"
            "-DUSE_MSVC_RUNTIME_LIBRARY_DLL:BOOL=${_commons_glfw_shared_runtime}")
    endif()

    set(GLFW_CXX_FLAGS "${ORIGINAL_CXX_FLAGS}")
    set(GLFW_C_FLAGS "${CMAKE_C_FLAGS}")

    if(APPLE)
        set(GLFW_CXX_FLAGS "${GLFW_CXX_FLAGS} -D'NS_FORMAT_ARGUMENT(A)=' -D_Nullable_result=_Nullable")
        set(GLFW_C_FLAGS "${GLFW_C_FLAGS} -D'NS_FORMAT_ARGUMENT(A)=' -D_Nullable_result=_Nullable")
    endif()

    set(COMMONS_GLFW_SOURCE_PATH ${CMAKE_BINARY_DIR}/_deps/glfw)
    set(GLFW_INSTALL_DIR ${CMAKE_CURRENT_BINARY_DIR}/glfw)

    if(WIN32)
        # Linux-only patch; skip it on Windows.
        set(COMMONS_GLFW_PATCH "")
    else()
        set(COMMONS_GLFW_PATCH patch -N -s -d ${COMMONS_GLFW_SOURCE_PATH}/ -p1 -i  "${CMAKE_CURRENT_SOURCE_DIR}/glfw_linux_patch.diff" || echo 1)
    endif()

    ExternalProject_Add(glfw PREFIX glfw
        GIT_REPOSITORY https://github.com/glfw/glfw.git
        GIT_TAG 3.5.1
        GIT_SHALLOW TRUE
        GIT_PROGRESS TRUE
        UPDATE_DISCONNECTED ${COMMONS_GLFW_UPDATE_DISCONNECTED}
        CMAKE_ARGS
            ${COMMONS_subproject_CMAKE_ARGS}
            "-DCMAKE_CXX_FLAGS:STRING=${GLFW_CXX_FLAGS}"
            "-DCMAKE_C_FLAGS:STRING=${GLFW_C_FLAGS}"
            "-DCMAKE_INSTALL_PREFIX=${GLFW_INSTALL_DIR}"
            "-DGLFW_BUILD_EXAMPLES=OFF"
            "-DGLFW_BUILD_TESTS=OFF"
            "-DGLFW_BUILD_DOCS=OFF"
            "-DGLFW_BUILD_WAYLAND=OFF"
            "-DGLFW_LIBRARY_TYPE=STATIC"
            ${GLFW_add_flags}
        SOURCE_DIR ${COMMONS_GLFW_SOURCE_PATH}
        PATCH_COMMAND ${COMMONS_GLFW_PATCH}
    )
    set(_commons_glfw_patch_step patch)
    if(COMMONS_GLFW_UPDATE_DISCONNECTED AND CMAKE_VERSION VERSION_GREATER_EQUAL "3.27")
        set(_commons_glfw_patch_step patch_disconnected)
    endif()
    if(NOT WIN32)
        ExternalProject_Add_StepDependencies(glfw ${_commons_glfw_patch_step}
            "${CMAKE_CURRENT_SOURCE_DIR}/glfw_linux_patch.diff")
    endif()
    if(APPLE)
        ExternalProject_Add_Step(glfw cocoa_monitor_patch
            COMMAND "${CMAKE_COMMAND}"
                "-DGLFW_SOURCE_DIR=<SOURCE_DIR>"
                "-DGIT_EXECUTABLE=${GIT_EXECUTABLE}"
                "-DGLFW_PATCH_FILE=${CMAKE_CURRENT_SOURCE_DIR}/glfw_cocoa_monitor_patch.diff"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/glfw_patch.cmake"
            DEPENDEES ${_commons_glfw_patch_step}
            DEPENDERS configure
            DEPENDS
                "${CMAKE_CURRENT_SOURCE_DIR}/glfw_cocoa_monitor_patch.diff"
                "${CMAKE_CURRENT_SOURCE_DIR}/glfw_patch.cmake"
        )
    endif()
    #PATCH_COMMAND git apply "${CMAKE_CURRENT_SOURCE_DIR}/glfw_linux_patch.diff" || echo 1
    
    set(GLFW_INCLUDE_DIR ${GLFW_INSTALL_DIR}/include)
    # Imported/interface include paths must exist when CMake generates consumers.
    # ExternalProject installs this directory later, so prepare its prefix now.
    file(MAKE_DIRECTORY "${GLFW_INCLUDE_DIR}")
    link_directories(${GLFW_INSTALL_DIR}/lib)
    message(STATUS "GLFW LIBRARIES install:${GLFW_INSTALL_DIR}")
    message(STATUS "glfw include: ${GLFW_INCLUDE_DIR}")

    if(APPLE)
        # make directories to avoid warning messages in Xcode
        file(MAKE_DIRECTORY "${GLFW_INSTALL_DIR}/lib/RelWithDebInfo")
        file(MAKE_DIRECTORY "${GLFW_INSTALL_DIR}/lib/Release")
        file(MAKE_DIRECTORY "${GLFW_INSTALL_DIR}/lib/Debug")
    endif()

    include_directories(${GLFW_INCLUDE_DIR})
    target_link_libraries (Commons::GLFW INTERFACE glfw3 Commons::OpenGL)
    target_include_directories(Commons::GLFW INTERFACE
      "$<BUILD_INTERFACE:${GLFW_INCLUDE_DIR}>"
      "$<INSTALL_INTERFACE:${GLFW_INSTALL_DIR}/lib>"
    )
    set_target_properties(Commons::GLFW PROPERTIES
      IMPORTED_LOCATION "glfw3"
      INTERFACE_INCLUDE_DIRECTORIES "${GLFW_INSTALL_DIR}/include"
      INTERFACE_LINK_DIRECTORIES "${GLFW_INSTALL_DIR}/lib"
    )

    add_dependencies(Commons::GLFW glfw Commons::OpenGL Commons::GLAD)

    target_link_libraries(Commons::GLFW INTERFACE Commons::GLAD)

    # this is circumventing some weird CMake shuffeling of dependencies. these libraries always have to go last
    # at least once, but multiple times if necessary.
    if(UNIX AND NOT APPLE)
        target_link_libraries(Commons::GLFW INTERFACE Commons::X11 pthread)
    endif()
endif()

#~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
#    BUILDING      I M G U I
#~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

set(imgui_version v1.93.0)
set(imgui_path "${CMAKE_BINARY_DIR}/_deps/imgui-${imgui_version}")
set(imgui_patch_command
    ${CMAKE_COMMAND}
        "-DIMGUI_SOURCE_DIR=<SOURCE_DIR>"
        "-DGIT_EXECUTABLE=${GIT_EXECUTABLE}"
        "-DIMGUI_PATCH_FILE=${CMAKE_CURRENT_SOURCE_DIR}/imgui_patch.diff"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/imgui_patch.cmake"
)

FetchContent_Declare(
    imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG ${imgui_version}
    GIT_SHALLOW TRUE
    GIT_PROGRESS TRUE
    SOURCE_DIR ${imgui_path}
    PATCH_COMMAND ${imgui_patch_command}
    UPDATE_DISCONNECTED 1
)

FetchContent_MakeAvailable(imgui)

message(STATUS "imgui: ${imgui_path}")
file(GLOB imgui_sources ${imgui_path}/*.cpp ${imgui_path}/*.h
    ${imgui_path}/backends/imgui_impl_glfw*.cpp ${imgui_path}/backends/imgui_impl_glfw*.h
)

if(COMMONS_WITH_OPENGL)
    if(NOT COMMONS_FOR_JS)
        set(imgui_sources ${imgui_sources} ${imgui_path}/backends/imgui_impl_opengl2.cpp ${imgui_path}/backends/imgui_impl_opengl2.h)
    endif() 
    if(NOT CMN_USE_OPENGL2 OR COMMONS_FOR_JS)
        set(imgui_sources ${imgui_sources} ${imgui_path}/backends/imgui_impl_opengl3.cpp ${imgui_path}/backends/imgui_impl_opengl3.h)
    endif()
endif()

if(APPLE AND CMAKE_CXX_COMPILER_ID MATCHES "^(Apple)?Clang$" AND METAL_LIBRARY)
    set(imgui_sources ${imgui_sources} ${imgui_path}/backends/imgui_impl_metal.mm ${imgui_path}/backends/imgui_impl_metal.h)
endif()

add_library(imgui STATIC ${imgui_sources})
target_compile_definitions(imgui PUBLIC IMGUI_USE_WCHAR32=1)
if(APPLE AND CMAKE_CXX_COMPILER_ID MATCHES "^(Apple)?Clang$")
    #target_compile_definitions(imgui PUBLIC TREX_ENABLE_EXPERIMENTAL_BLUR=0)
endif()

include_directories(${imgui_path})

if(APPLE AND CMAKE_CXX_COMPILER_ID MATCHES "^(Apple)?Clang$")
    #set_property (TARGET imgui APPEND_STRING PROPERTY COMPILE_FLAGS "-fobjc-arc -D'NS_FORMAT_ARGUMENT(A)=' -D_Nullable_result=_Nullable")
endif()

add_library (Commons::IMGUI INTERFACE IMPORTED GLOBAL)

target_link_libraries(Commons::IMGUI INTERFACE imgui Commons::GLFW)
target_include_directories(Commons::IMGUI INTERFACE
  "$<BUILD_INTERFACE:${INSTALL_DIR}/include>"
  "$<INSTALL_INTERFACE:${INSTALL_DIR}/lib>"
)
set_target_properties(Commons::IMGUI PROPERTIES
  IMPORTED_LOCATION "imgui"
  INTERFACE_INCLUDE_DIRECTORIES "${imgui_path}"
  #INTERFACE_LINK_DIRECTORIES "${imgui_path}/lib"
)

add_dependencies(imgui Commons::GLFW)

if(COMMONS_WITH_OPENGL)    
    message(STATUS "Commons with OpenGL -----> linking GLAD")
    target_compile_definitions(Commons::IMGUI INTERFACE IMGUI_IMPL_OPENGL_LOADER_GLAD=true)
    target_link_libraries(Commons::IMGUI INTERFACE Commons::GLAD)
endif()

#~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
#    FINDING      F F M P E G
#~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
add_library (Commons::FFMPEG INTERFACE IMPORTED GLOBAL)

if(WITH_FFMPEG)
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(PC_AVCODEC QUIET libavcodec)
    endif()
    find_path(AVCODEC_INCLUDE_DIR libavcodec/avcodec.h)
    find_library(AVCODEC_LIBRARY avcodec)

    find_path(AVFORMAT_INCLUDE_DIR libavformat/avformat.h)
    find_library(AVFORMAT_LIBRARY avformat)

    find_path(AVUTIL_INCLUDE_DIR libavutil/avutil.h)
    find_library(AVUTIL_LIBRARY avutil)

    #find_path(LIBSWSSCALE_INCLUDE_DIR libswscale/swsscale.h)
    find_library(LIBSWSSCALE_LIBRARY swscale)

    get_filename_component(FFMPEG_DIR "${AVCODEC_LIBRARY}" DIRECTORY)
    message(STATUS "AVCODEC_INCLUDE_DIR = ${AVCODEC_INCLUDE_DIR}/ vs. ${FFMPEG_DIR}")

    # File video I/O uses codecs and formats; webcam indices use OpenCV's camera backends.
    set(OPENCV_EXTRA_FLAGS ${OPENCV_EXTRA_FLAGS} 
        -DFFMPEG_DIR:PATH=${FFMPEG_DIR}
        -DFFMPEG_LIB_DIR:PATH=${FFMPEG_DIR}
        -DFFMPEG_INCLUDE_DIRS=${AVCODEC_INCLUDE_DIR}
        -DOPENCV_FFMPEG_USE_FIND_PACKAGE=ON
        -DOPENCV_FFMPEG_ENABLE_LIBAVDEVICE=OFF
    )

    if(NOT AVCODEC_LIBRARY OR NOT AVFORMAT_LIBRARY OR NOT AVUTIL_LIBRARY OR NOT LIBSWSSCALE_LIBRARY)
        message(FATAL_ERROR
            "WITH_FFMPEG=ON requires environment-provided shared FFmpeg libraries. "
            "Detected avcodec='${AVCODEC_LIBRARY}', avformat='${AVFORMAT_LIBRARY}', avutil='${AVUTIL_LIBRARY}', "
            "swscale='${LIBSWSSCALE_LIBRARY}'. Install FFmpeg and add its prefix to CMAKE_PREFIX_PATH."
        )
    else()
        set(FFMPEG_INCLUDE_DIRS ${AVCODEC_INCLUDE_DIR} ${AVFORMAT_INCLUDE_DIR} ${AVUTIL_INCLUDE_DIR})
        set(FFMPEG_LIBRARIES ${AVCODEC_LIBRARY} ${AVFORMAT_LIBRARY} ${AVUTIL_LIBRARY} ${LIBSWSSCALE_LIBRARY})
        if(EMSCRIPTEN)
            find_library(SWRESAMPLE_LIBRARY swresample REQUIRED)
            find_library(X264_LIBRARY x264 REQUIRED)
            get_filename_component(codec_prefix "${FFMPEG_DIR}" DIRECTORY)
            list(APPEND OPENCV_EXTRA_FLAGS "-DCMAKE_FIND_ROOT_PATH:PATH=${codec_prefix}")
            set(FFMPEG_LIBRARIES ${AVFORMAT_LIBRARY} ${AVCODEC_LIBRARY} ${LIBSWSSCALE_LIBRARY}
                ${SWRESAMPLE_LIBRARY} ${AVUTIL_LIBRARY} ${X264_LIBRARY})
        endif()
        message(STATUS "Found ffmpeg: ${FFMPEG_LIBRARIES}")
        target_link_libraries(Commons::FFMPEG INTERFACE ${FFMPEG_LIBRARIES})
        include_directories(${FFMPEG_INCLUDE_DIRS})

        target_include_directories(Commons::FFMPEG INTERFACE
            ${FFMPEG_INCLUDE_DIRS})
        set(_commons_ffmpeg_provider "environment")
        set(_commons_ffmpeg_version "${PC_AVCODEC_VERSION}")
        if(NOT _commons_ffmpeg_version)
            set(_commons_ffmpeg_version "unknown")
        endif()
        set(_commons_ffmpeg_path "${FFMPEG_DIR}")
    endif()
else()
    set(_commons_ffmpeg_provider "disabled")
    set(_commons_ffmpeg_version "n/a")
    set(_commons_ffmpeg_path "n/a")
endif()


#~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
#    BUILDING      P Y B I N D 1 1
#~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
set(pybind11_external OFF)
set(pybind11_version_tag "v3.1.0")

if(${CMAKE_VERSION} VERSION_LESS "3.11.0" AND NOT COMMONS_NO_PYTHON)
    set(pybind11_install_dir ${CMAKE_BINARY_DIR}/pybind11)
    ExternalProject_Add (pybind11
        PREFIX ${pybind11_install_dir}
        CMAKE_ARGS
            -DCMAKE_INSTALL_PREFIX:PATH=<INSTALL_DIR>
            -DPYBIND11_TEST=OFF
            -DPYBIND11_INSTALL=ON
            ${COMMONS_subproject_CMAKE_ARGS}

        GIT_REPOSITORY https://github.com/pybind/pybind11
        GIT_TAG        ${pybind11_version_tag}
        GIT_SHALLOW TRUE
        GIT_PROGRESS TRUE
        UPDATE_COMMAND ""
    )
    ExternalProject_Get_Property(pybind11 INSTALL_DIR)

    set(pybind11_external ON)
    set(pybind11_LIBRARY ${PYTHON_LIBRARIES} )
    set(pybind11_LIBRARY pybind11::pybind11 pybind11::embed pybind11::module )
    include_directories(${pybind11_install_dir}/include)
    include_directories(${PYTHON_INCLUDE_DIRS})
    message(STATUS "pybind11 external_project ${PYTHON_INCLUDE_DIRS} ${INSTALL_DIR} ${pybind11_LIBRARY}")

elseif(NOT COMMONS_NO_PYTHON)
    FetchContent_Declare(
        pybind11
        GIT_REPOSITORY https://github.com/pybind/pybind11
        GIT_TAG        ${pybind11_version_tag}
        GIT_SHALLOW TRUE
        GIT_PROGRESS TRUE
    )

    FetchContent_MakeAvailable(pybind11)

    message(STATUS "PYTHON VARS: lib:${PYTHON_LIBRARY} inc:${PYTHON_INCLUDE_DIR} exec:${PYTHON_EXECUTABLE}")
endif()

#~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
#    BUILDING      L I B Z
#~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
add_library (Commons::LibZ INTERFACE IMPORTED GLOBAL)
if(COMMONS_BUILD_ZLIB)
    message(STATUS "Building bundled zlib")
    set(zlib_install_dir "${CMAKE_BINARY_DIR}/zlib")

    if(WIN32)
        set(ZLIB_LIBRARY "${zlib_install_dir}/lib/zlibstatic$<IF:$<CONFIG:Debug>,d,>.lib")
        set(COMMONS_subproject_CMAKE_ARGS1 ${COMMONS_subproject_CMAKE_ARGS}
            -DCMAKE_STATIC_LINKER_FLAGS_INIT="/LIBPATH:\"${zlib_install_dir}/lib\"")
    else()
        set(ZLIB_LIBRARY "${zlib_install_dir}/lib/libz$<IF:$<CONFIG:Debug>,d,>.a")
        set(COMMONS_subproject_CMAKE_ARGS1 ${COMMONS_subproject_CMAKE_ARGS})
    endif()

    if(APPLE)
        set(ZLIB_PATCH patch -N -s -p1 -i ${CMAKE_CURRENT_SOURCE_DIR}/zlib_patch.patch || echo 1)
    else()
        set(ZLIB_PATCH "")
    endif()

    set(_zlib_install_byproducts)
    if((CMAKE_SYSTEM_NAME STREQUAL "Linux" OR EMSCRIPTEN) AND CMAKE_GENERATOR MATCHES "^Ninja")
        set(_zlib_install_byproducts INSTALL_BYPRODUCTS "${ZLIB_LIBRARY}")
    endif()
    
    EXTERNALPROJECT_ADD(Z_LIB
        PREFIX ${zlib_install_dir}
        GIT_REPOSITORY https://github.com/mooch443/zlib.git
        GIT_TAG master
        GIT_SHALLOW TRUE
        GIT_PROGRESS TRUE
        UPDATE_COMMAND ""
        PATCH_COMMAND "${ZLIB_PATCH}"

        INSTALL_DIR ${zlib_install_dir}
        ${_zlib_install_byproducts}
        CMAKE_ARGS ${COMMONS_subproject_CMAKE_ARGS1} -DCMAKE_DEBUG_POSTFIX=d -DBUILD_STATIC_AND_SHARED=OFF -DBUILD_SHARED_LIBS=OFF -DCMAKE_INSTALL_PREFIX=${zlib_install_dir}
        -DBUILD_STATIC_AND_SHARED=OFF -DBUILD_SHARED_LIBS=OFF -DBUILD_EXAMPLES=OFF
    )
    
    target_link_libraries(Commons::LibZ INTERFACE "${ZLIB_LIBRARY}")
    add_dependencies(Commons::LibZ Z_LIB)

    set(ZLIB_INCLUDE_DIR "${zlib_install_dir}/include")
    include_directories(${ZLIB_INCLUDE_DIR})

    if(APPLE)
        # make directories to avoid warning messages in Xcode
        file(MAKE_DIRECTORY "${zlib_install_dir}")
        file(MAKE_DIRECTORY "${zlib_install_dir}/lib")
        file(MAKE_DIRECTORY "${zlib_install_dir}/lib/RelWithDebInfo")
        file(MAKE_DIRECTORY "${zlib_install_dir}/lib/Release")
        file(MAKE_DIRECTORY "${zlib_install_dir}/lib/Debug")
    endif()

    file(MAKE_DIRECTORY ${ZLIB_INCLUDE_DIR})
    target_include_directories(Commons::LibZ INTERFACE
        "$<BUILD_INTERFACE:${ZLIB_INCLUDE_DIR}>")
    set(_commons_zlib_provider "custom")
    set(_commons_zlib_version "bundled master")
    set(_commons_zlib_path "${zlib_install_dir}")
else()
    find_package(ZLIB REQUIRED)
    target_link_libraries(Commons::LibZ INTERFACE ZLIB::ZLIB)
    if(DEFINED ZLIB_VERSION)
        set(_commons_zlib_version "${ZLIB_VERSION}")
    else()
        set(_commons_zlib_version "${ZLIB_VERSION_STRING}")
    endif()
    if(NOT _commons_zlib_version)
        set(_commons_zlib_version "unknown")
    endif()
    set(_commons_zlib_provider "environment")
    set(_commons_zlib_path "${ZLIB_LIBRARIES}")
endif()

#~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
#    BUILDING      L I B Z I P
#~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
add_library (Commons::LibZIP INTERFACE IMPORTED GLOBAL)

if(NOT COMMONS_BUILD_ZIP)
    find_package(libzip CONFIG QUIET)
    if(TARGET libzip::zip)
        target_link_libraries(Commons::LibZIP INTERFACE libzip::zip)
        set(_commons_libzip_version "${libzip_VERSION}")
        set(_commons_libzip_path "${libzip_DIR}")
    else()
        find_package(Zip REQUIRED)
        target_link_libraries(Commons::LibZIP INTERFACE ZIP::ZIP)
        set(_commons_libzip_version "${ZIP_VERSION}")
        set(_commons_libzip_path "${ZIP_LIBRARY}")
    endif()
    if(NOT _commons_libzip_version)
        set(_commons_libzip_version "unknown")
    endif()
    set(_commons_libzip_provider "environment")
endif()

if(COMMONS_BUILD_ZLIB)
    if(WIN32)
        set(COMMONS_subproject_CMAKE_ARGS ${COMMONS_subproject_CMAKE_ARGS}
            -DZLIB_INCLUDE_DIR:PATH=${zlib_install_dir}/include
            -DZLIB_LIBRARY_DEBUG:FILEPATH=${zlib_install_dir}/lib/zlibstaticd.lib
            -DZLIB_LIBRARY_RELEASE:FILEPATH=${zlib_install_dir}/lib/zlibstatic.lib
            -DZLIB_LIBRARY_RELWITHDEBINFO:FILEPATH=${zlib_install_dir}/lib/zlibstatic.lib
        )
        
    else()
        set(COMMONS_subproject_CMAKE_ARGS ${COMMONS_subproject_CMAKE_ARGS}
            -DZLIB_INCLUDE_DIR:PATH=${zlib_install_dir}/include
            -DZLIB_LIBRARY_RELEASE:FILEPATH=${zlib_install_dir}/lib/libz.a
            -DZLIB_LIBRARY_DEBUG:FILEPATH=${zlib_install_dir}/lib/libzd.a
            -DZLIB_LIBRARY_RELWITHDEBINFO:FILEPATH=${zlib_install_dir}/lib/libz.a
        )
    endif()
endif()

if(COMMONS_BUILD_ZIP)
    set(libzip_install_dir "${CMAKE_BINARY_DIR}/libzip")
    set(LIBZIP_LIBRARY "${libzip_install_dir}/lib/zip$<IF:$<CONFIG:Debug>,d,>.lib")
    
    if(NOT WIN32)
        set(LIBZIP_LIBRARY "${libzip_install_dir}/lib/libzip$<IF:$<CONFIG:Debug>,d,>.a")
    endif()

    if(EMSCRIPTEN)
        set(ZIP_PATCH patch -N -s -d ${libzip_install_dir}/src/libzip -p1 -i ${CMAKE_CURRENT_SOURCE_DIR}/libzip_emscripten.diff || echo 1)
    else()
        set(ZIP_PATCH "")
    endif()

    set(_libzip_install_byproducts)
    if((CMAKE_SYSTEM_NAME STREQUAL "Linux" OR EMSCRIPTEN) AND CMAKE_GENERATOR MATCHES "^Ninja")
        set(_libzip_install_byproducts INSTALL_BYPRODUCTS "${LIBZIP_LIBRARY}")
    endif()
    
    ExternalProject_Add(libzip
        PREFIX ${libzip_install_dir}
        GIT_REPOSITORY https://github.com/nih-at/libzip.git
        GIT_TAG v1.12.1
        GIT_SHALLOW TRUE
        GIT_PROGRESS TRUE
        PATCH_COMMAND "${ZIP_PATCH}"
        ${_libzip_install_byproducts}
        CMAKE_ARGS
            ${libzip_configure}
            ${COMMONS_subproject_CMAKE_ARGS}
            -DENABLE_BZIP2=OFF
            -DBUILD_REGRESS=OFF
            -DBUILD_EXAMPLES=OFF
            -DBUILD_DOC=OFF
            -DBUILD_TOOLS=OFF
            -DENABLE_GNUTLS:BOOL=OFF
            -DENABLE_OPENSSL:BOOL=OFF
            -DENABLE_LZMA:BOOL=OFF
            -DENABLE_COMMONCRYPTO:BOOL=OFF
            -DENABLE_ZSTD:BOOL=OFF
            -DCMAKE_DEBUG_POSTFIX=d
    )
    
    if(COMMONS_BUILD_ZLIB)
        add_dependencies(libzip Z_LIB)
        if((CMAKE_SYSTEM_NAME STREQUAL "Linux" OR EMSCRIPTEN) AND CMAKE_GENERATOR MATCHES "^Ninja")
            ExternalProject_Add_StepDependencies(libzip configure Z_LIB)
        endif()
    endif()

    set(LIBZIP_INCLUDE_DIR "${libzip_install_dir}/include")
    
    include_directories(${LIBZIP_INCLUDE_DIR})
    target_link_libraries(Commons::LibZIP INTERFACE "${LIBZIP_LIBRARY}" Commons::LibZ)

    file(MAKE_DIRECTORY ${LIBZIP_INCLUDE_DIR})
    if(APPLE)
        # make directories to avoid warning messages in Xcode
        file(MAKE_DIRECTORY "${libzip_install_dir}/lib/RelWithDebInfo")
        file(MAKE_DIRECTORY "${libzip_install_dir}/lib/Release")
        file(MAKE_DIRECTORY "${libzip_install_dir}/lib/Debug")
    endif()

    target_include_directories(Commons::LibZIP INTERFACE
        "$<BUILD_INTERFACE:${LIBZIP_INCLUDE_DIR}>")

    add_dependencies(Commons::LibZIP libzip)
    set(_commons_libzip_provider "custom")
    set(_commons_libzip_version "1.12.1")
    set(_commons_libzip_path "${libzip_install_dir}")
endif()

#~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
#    BUILDING      L I B P N G
#~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

add_library (Commons::LibPNG INTERFACE IMPORTED GLOBAL)

if(COMMONS_BUILD_PNG)
    message(STATUS "Commons will build PNG.")
    set(png_install_dir "${CMAKE_BINARY_DIR}/libpng")
    set(PNG_LIBRARY "png")

    message(STATUS "PNG_LIBRARY = ${PNG_LIBRARY}")
    #message(STATUS "COMMONS_subproject_CMAKE_ARGS ${COMMONS_subproject_CMAKE_ARGS}")

    # have to apply a patch solely for M1 builds
    # https://github.com/glennrp/libpng/issues/372
    if(APPLE)
        set(PNG_PATCH patch -N -s -d ${png_install_dir}/src/libpng_custom -p1 -i ${CMAKE_CURRENT_SOURCE_DIR}/lib_png_m1patch.diff || echo 1)
    else()
        set(PNG_PATCH "")
    endif()

    set(_libpng_install_byproducts)
    if((CMAKE_SYSTEM_NAME STREQUAL "Linux" OR EMSCRIPTEN) AND CMAKE_GENERATOR MATCHES "^Ninja")
        set(_libpng_install_byproducts INSTALL_BYPRODUCTS
            "${png_install_dir}/lib/libpng16$<IF:$<CONFIG:Debug>,d,>.a")
    endif()

    #URL ftp://ftp.simplesystems.org/pub/libpng/png/src/history/libpng15/libpng-1.5.10.tar.gz
    #URL_MD5 9e5d864bce8f06751bbd99962ecf4aad
    EXTERNALPROJECT_ADD(libpng_custom
        PREFIX ${png_install_dir}
        #PATCH_COMMAND ${PNG_PATCH}

        GIT_REPOSITORY  https://github.com/pnggroup/libpng.git
        GIT_TAG v1.6.59
        GIT_SHALLOW TRUE
        GIT_PROGRESS TRUE

        INSTALL_DIR ${png_install_dir}
        ${_libpng_install_byproducts}
        CMAKE_ARGS ${COMMONS_subproject_CMAKE_ARGS} -DPNG_TESTS:BOOL=OFF -DPNG_SHARED:BOOL=OFF -DPNG_STATIC:BOOL=ON -DPNG_TOOLS:BOOL=OFF
    )

    if(COMMONS_BUILD_ZLIB)
        add_dependencies(libpng_custom Z_LIB)
        if((CMAKE_SYSTEM_NAME STREQUAL "Linux" OR EMSCRIPTEN) AND CMAKE_GENERATOR MATCHES "^Ninja")
            ExternalProject_Add_StepDependencies(libpng_custom configure Z_LIB)
        endif()
    endif()

    include_directories(${png_install_dir}/include)
    link_directories(${png_install_dir}/lib)
    message(STATUS "libpng dir ${png_install_dir}/lib")
    message(STATUS "png library ${PNG_LIBRARY}")

    if(WIN32)
        set(PNG_LIBRARY "${png_install_dir}/lib/libpng16_static$<IF:$<CONFIG:Debug>,d,>.lib")
    else()
        set(PNG_LIBRARY "${png_install_dir}/lib/libpng16$<IF:$<CONFIG:Debug>,d,>.a")
    endif()
    
    message(STATUS "png library ${PNG_LIBRARY}")
    target_link_libraries(Commons::LibPNG INTERFACE "${PNG_LIBRARY}" Commons::LibZ)
    add_dependencies(Commons::LibPNG libpng_custom)

    file(MAKE_DIRECTORY "${png_install_dir}/include")
    
    if(APPLE)
        # make directories to avoid warning messages in Xcode
        file(MAKE_DIRECTORY "${png_install_dir}/lib")
        file(MAKE_DIRECTORY "${png_install_dir}/lib/RelWithDebInfo")
        file(MAKE_DIRECTORY "${png_install_dir}/lib/Release")
        file(MAKE_DIRECTORY "${png_install_dir}/lib/Debug")
    endif()

    target_include_directories(Commons::LibPNG INTERFACE
        "$<BUILD_INTERFACE:${png_install_dir}/include>")

    set(_commons_png_provider "custom")
    set(_commons_png_version "1.6.59")
    set(_commons_png_path "${png_install_dir}")

    if(WIN32)
       set(COMMONS_subproject_CMAKE_ARGS ${COMMONS_subproject_CMAKE_ARGS}
            -DPNG_LIBRARY_RELEASE:FILEPATH=${png_install_dir}/lib/libpng16_static.lib
            -DPNG_LIBRARY_RELWITHDEBINFO:FILEPATH=${png_install_dir}/lib/libpng16_static.lib
            -DPNG_LIBRARY_DEBUG:FILEPATH=${png_install_dir}/lib/libpng16_staticd.lib
            -DPNG_PNG_INCLUDE_DIR:FILEPATH=${png_install_dir}/include)
   else()
        set(COMMONS_subproject_CMAKE_ARGS ${COMMONS_subproject_CMAKE_ARGS}
            -DPNG_LIBRARY_RELEASE:FILEPATH=${png_install_dir}/lib/libpng16.a
            -DPNG_LIBRARY_RELWITHDEBINFO:FILEPATH=${png_install_dir}/lib/libpng16.a
            -DPNG_LIBRARY_DEBUG:FILEPATH=${png_install_dir}/lib/libpng16d.a
            -DPNG_PNG_INCLUDE_DIR:FILEPATH=${png_install_dir}/include
        )
   endif()
else()
    find_package(PNG REQUIRED)
    target_link_libraries(Commons::LibPNG INTERFACE PNG::PNG)
    set(_commons_png_provider "environment")
    set(_commons_png_version "${PNG_VERSION_STRING}")
    if(NOT _commons_png_version AND DEFINED PNG_VERSION)
        set(_commons_png_version "${PNG_VERSION}")
    endif()
    if(NOT _commons_png_version)
        set(_commons_png_version "unknown")
    endif()
    set(_commons_png_path "${PNG_LIBRARIES}")
endif()

#~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
#    BUILDING      O P E N C V
#~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
add_library (Commons::OpenCV INTERFACE IMPORTED GLOBAL)

if(COMMONS_BUILD_OPENCV AND UNIX)
    # find libavif
    find_library(AVIF_LIBRARY avif)
    find_path(AVIF_INCLUDE_DIR avif/avif.h)
    if(AVIF_LIBRARY AND AVIF_INCLUDE_DIR)
        message(STATUS "Found libavif: ${AVIF_LIBRARY} ${AVIF_INCLUDE_DIR}")
        set(OPENCV_EXTRA_FLAGS ${OPENCV_EXTRA_FLAGS}
            -DAVIF_INCLUDE_DIR=${AVIF_INCLUDE_DIR}
            -DAVIF_LIBRARY=${AVIF_LIBRARY}
        )
    else()
        message(STATUS "libavif not found.")
    endif()
endif()

if(NOT COMMONS_BUILD_OPENCV)
    set(_commons_opencv_components
        core imgproc imgcodecs flann photo video videoio highgui features2d calib3d)

    if(WIN32)
        # Keep the pre-profile Windows runtime hint for environment providers.
        # OpenCV configs predating VS 2026 do not perform their own vc18 ->
        # vc17 fallback, so probe the provider's VS 2022 binaries explicitly.
        set(OpenCV_STATIC OFF)
        set(_commons_opencv_runtime_candidates "${OpenCV_RUNTIME}")
        if(OpenCV_RUNTIME STREQUAL "vc18")
            list(APPEND _commons_opencv_runtime_candidates vc17)
        endif()

        set(OpenCV_FOUND FALSE)
        foreach(_commons_opencv_runtime IN LISTS _commons_opencv_runtime_candidates)
            set(OpenCV_RUNTIME "${_commons_opencv_runtime}")
            unset(OpenCV_FOUND)
            find_package(OpenCV 4 QUIET CONFIG COMPONENTS ${_commons_opencv_components})
            if(OpenCV_FOUND)
                message(STATUS "Selected environment OpenCV Windows runtime: ${OpenCV_RUNTIME}")
                break()
            endif()
        endforeach()

        if(NOT OpenCV_FOUND)
            list(JOIN _commons_opencv_runtime_candidates ", " _commons_opencv_runtime_list)
            message(FATAL_ERROR
                "The environment OpenCV provider has no usable Windows binaries for "
                "runtime(s) ${_commons_opencv_runtime_list}. Install an OpenCV 4.x provider "
                "with binaries for one of those runtimes or set OpenCV_DIR to one. "
                "MSVC_VERSION='${MSVC_VERSION}', OpenCV_DIR='${OpenCV_DIR}'."
            )
        endif()
    else()
        find_package(OpenCV 4 REQUIRED CONFIG COMPONENTS ${_commons_opencv_components})
    endif()
    if(OpenCV_VERSION VERSION_GREATER_EQUAL 5)
        message(FATAL_ERROR
            "The environment OpenCV provider must be OpenCV 4.x; found ${OpenCV_VERSION} at ${OpenCV_DIR}."
        )
    endif()
    target_link_libraries(Commons::OpenCV INTERFACE ${OpenCV_LIBS})
    target_include_directories(Commons::OpenCV INTERFACE ${OpenCV_INCLUDE_DIRS})
    set(_commons_opencv_provider "environment")
    set(_commons_opencv_version "${OpenCV_VERSION}")
    set(_commons_opencv_path "${OpenCV_DIR}")
    set(OpenCV_LIBS Commons::OpenCV)
endif()

if(COMMONS_BUILD_OPENCV)
    if(WIN32)
        set(OpenCV_STATIC ON)
    endif()
    set(trigger_build_dir "${CMAKE_BINARY_DIR}/force_opencv")
    set(BUILD_SHARED_LIBS OFF)
    message(STATUS "Building OpenCV...")
    message(STATUS "Current NASM = ${CMAKE_ASM_NASM_COMPILER}")
    
    if(UNIX AND WITH_FFMPEG)
        get_filename_component(PKG_CONFIG_PATH "${AVCODEC_LIBRARY}" DIRECTORY)
        
        set(CMAKE_PREFIX_PATH ${CMAKE_PREFIX_PATH} $ENV{PKG_CONFIG_PATH})
        set(ENV{PKG_CONFIG_PATH} "${PKG_CONFIG_PATH}/pkgconfig:$ENV{PKG_CONFIG_PATH}")
        message(STATUS "PKG_CONFIG_PATH: $ENV{PKG_CONFIG_PATH}")
    endif()
    
    message(STATUS "CMAKE_CXX_FLAGS_DEBUG: ${CMAKE_CXX_FLAGS_DEBUG}")
   
   if(COMMONS_CONDA_PACKAGE_INSTALL)
		set(COMMONS_CMAKE_BUILD_TYPE Release)
   else()
		set(COMMONS_CMAKE_BUILD_TYPE $<$<CONFIG:Debug>:Release>$<$<CONFIG:Release>:Debug>)
   endif()
   
   message(STATUS "COMMONS_CMAKE_BUILD_TYPE ${COMMONS_CMAKE_BUILD_TYPE}")
   message(STATUS "ALL COMMONS_subproject_CMAKE_ARGS: ${COMMONS_subproject_CMAKE_ARGS}")
   set(OPENCV_CXX_FLAGS "${ORIGINAL_CXX_FLAGS}")
   set(OPENCV_C_FLAGS "${CMAKE_C_FLAGS}")

    if(UNIX AND NOT APPLE)
        set(OPENCV_USE_PCH OFF)
    else()
        set(OPENCV_USE_PCH ON)
    endif()

    if(CMAKE_MSVC_RUNTIME_LIBRARY MATCHES "DLL")
        set(COMMONS_OPENCV_STATIC_CRT OFF)
    else()
        set(COMMONS_OPENCV_STATIC_CRT ON)
    endif()

   if(COMMONS_FOR_JS)
    IF(NOT CMAKE_BUILD_TYPE)
       SET(CMAKE_BUILD_TYPE Release FORCE)
    ENDIF()

    set(OPENCV_CXX_FLAGS "${OPENCV_CXX_FLAGS}")
    set(OPENCV_C_FLAGS "${OPENCV_CXX_FLAGS}")
    set(OPENCV_CMAKE_ARGS 
            -DCMAKE_ASM_NASM_COMPILER:FILEPATH=${CMAKE_ASM_NASM_COMPILER}
            -DBUILD_IPP_IW=OFF 
            -DBUILD_ITT=OFF 
            -DWITH_1394=OFF 
            -DWITH_CUDA=OFF 
            -DWITH_JPEG=ON
            -DBUILD_JPEG=ON
            -DENABLE_LIBJPEG_TURBO_SIMD=OFF
            -DWITH_CUFFT=OFF 
            -DWITH_GSTREAMER=OFF 
            -DWITH_IPP=OFF 
            -DWITH_JASPER=OFF 
            -DWITH_WEBP=ON
            -DWITH_OPENEXR=OFF 
            -DWITH_PVAPI=OFF 
            -DWITH_GIGEAPI=OFF 
            -DWITH_QT=OFF 
            -DWITH_GTK=OFF
            -DWITH_TIFF=OFF 
            -DWITH_V4L=OFF 
            -DBUILD_PROTOBUF:BOOL=OFF
            -DWITH_LIBV4L=OFF 
            -DWITH_OPENCL=OFF 
            -DWITH_OPENCLAMDFFT=OFF 
            -DWITH_OPENCLAMDBLAS=OFF 
            -DWITH_MATLAB=OFF 
            -DWITH_GPHOTO2=OFF 
            -DWITH_LAPACK=OFF 
            -DWITH_DC1394=OFF
            -DWITH_XINE=OFF
            -DBUILD_opencv_apps=OFF 
            -DBUILD_ANDROID_EXAMPLES=OFF 
            -DBUILD_DOCS=OFF 
            -DBUILD_PACKAGE=OFF 
            -DBUILD_PERF_TESTS=OFF 
            -DBUILD_TESTS=OFF 
            -DBUILD_FAT_JAVA_LIB=OFF 
            -DENABLE_PRECOMPILED_HEADERS=${OPENCV_USE_PCH}
            -DBUILD_opencv_highgui=ON
            -DBUILD_opencv_dnn:BOOL=OFF 
            -DBUILD_opencv_gapi:BOOL=OFF
            -DBUILD_opencv_ml:BOOL=OFF
            -DWITH_VA:BOOL=ON
            -DBUILD_opencv_video=ON
            -DBUILD_opencv_videoio=ON
            -DBUILD_opencv_flann:BOOL=ON
            -DBUILD_opencv_photo=ON
            -DBUILD_opencv_stitching=OFF 
            -DBUILD_opencv_superres=OFF 
            -DBUILD_opencv_ts=OFF 
            -DBUILD_opencv_videostab=OFF 
            -DBUILD_opencv_aruco=OFF 
            -DBUILD_opencv_bgsegm=OFF 
            -DBUILD_opencv_bioinspired=OFF 
            -DBUILD_opencv_ccalib=OFF 
            -DBUILD_opencv_cnn_3dobj=OFF 
            -DBUILD_opencv_contrib_world=OFF 
            -DBUILD_opencv_cvv=OFF 
            -DBUILD_opencv_datasets=OFF 
            -DBUILD_opencv_dnns_easily_fooled=OFF 
            -DBUILD_opencv_dnn_modern=OFF 
            -DBUILD_opencv_dpm=OFF 
            -DBUILD_opencv_face=OFF 
            -DBUILD_opencv_freetype=OFF 
            -DBUILD_opencv_fuzzy=OFF 
            -DBUILD_opencv_hdf=OFF 
            -DBUILD_opencv_img_hash=OFF 
            -DBUILD_opencv_shape=OFF 
            -DBUILD_opencv_line_descriptor=OFF 
            -DBUILD_opencv_matlab=OFF 
            -DBUILD_opencv_optflow=OFF 
            -DBUILD_opencv_phase_unwrapping=OFF 
            -DBUILD_opencv_plot=OFF 
            -DBUILD_opencv_python_bindings_generator=OFF 
            -DBUILD_opencv_reg=OFF 
            -DBUILD_opencv_rgbd=OFF 
            -DBUILD_opencv_saliency=OFF 
            -DBUILD_opencv_structured_light=OFF 
            -DBUILD_opencv_surface_matching=OFF 
            -DBUILD_opencv_text=OFF 
            -DBUILD_opencv_tracking=OFF 
            -DBUILD_opencv_ximgproc=OFF 
            -DBUILD_opencv_xobjdetect=OFF 
            -DBUILD_opencv_xphoto=OFF
            -DWITH_FFMPEG:BOOL=${WITH_FFMPEG}
            -DOPENCV_FFMPEG_USE_FIND_PACKAGE=ON
            -DBUILD_DOCS=OFF
            -DBUILD_EXAMPLES:BOOL=FALSE
            -DBUILD_FAT_JAVA_LIB=OFF
            -DBUILD_IPP_IW=OFF
            -DWITH_OBSENSOR=OFF
            -DBUILD_PACKAGE=OFF
            -DBUILD_PERF_TESTS=OFF
            -DBUILD_SHARED_LIBS=OFF
            -DBUILD_TESTS:BOOL=OFF
            -DBUILD_OPENJPEG:BOOL=OFF
            -DWITH_OPENJPEG:BOOL=OFF
            -DBUILD_WITH_DEBUG_INFO=OFF
            -DCV_ENABLE_INTRINSICS=OFF
            -DCPU_BASELINE=
            -DCPU_BASELINE_DISABLE=
            -DCPU_DISPATCH=
            -DCV_DISABLE_OPTIMIZATION=ON 
            -DWITH_PROTOBUF:BOOL=OFF
            -DCPU_BASELINE= 
            -DCPU_DISPATCH=
            -DCMAKE_BUILD_TYPE=Release
            -DWITH_PTHREADS_PF=OFF
            -DCMAKE_CONFIGURATION_TYPES:STRING=Release
            -DOPENCV_ENABLE_NONFREE=OFF
            -DWITH_FFTW=OFF
            -DPKG_CONFIG_USE_STATIC_LIBS=ON
            -DWITH_AVIF=OFF
            -DWITH_HEIF=OFF
    )
            #-DCMAKE_CONFIGURATION_TYPES:STRING=Debug;Release

else()
    set(OPENCV_CXX_FLAGS "${OPENCV_CXX_FLAGS} -D'NS_FORMAT_ARGUMENT(A)=' -D_Nullable_result=_Nullable")
    set(OPENCV_C_FLAGS "${OPENCV_C_FLAGS} -D'NS_FORMAT_ARGUMENT(A)=' -D_Nullable_result=_Nullable")
    if(NOT COMMONS_NO_PYTHON)
        execute_process(
            COMMAND "${PYTHON_EXECUTABLE}" -c "if True:
        from distutils import sysconfig as sc
        print(sc.get_python_lib(prefix='', plat_specific=True))"
            OUTPUT_VARIABLE PYTHON_SITE
            OUTPUT_STRIP_TRAILING_WHITESPACE)
        file(TO_CMAKE_PATH "${Python_ROOT_DIR}/${PYTHON_SITE}" PYTHON_SITE)
        message(STATUS "Python site-packages directory is ${PYTHON_SITE}")
    endif()
    
    set(OPENCV_CMAKE_ARGS
            -DCMAKE_ASM_NASM_COMPILER:FILEPATH=${CMAKE_ASM_NASM_COMPILER}
            -DBUILD_DOCS:BOOL=FALSE
            -DBUILD_EXAMPLES:BOOL=FALSE
            -DBUILD_TESTS:BOOL=FALSE
            -DBUILD_SHARED_LIBS:BOOL=FALSE
            -DBUILD_NEW_PYTHON_SUPPORT:BOOL=OFF
            -DBUILD_WITH_DEBUG_INFO=OFF
            -DWITH_EIGEN:BOOL=FALSE
            -DWITH_CUDA:BOOL=FALSE
            -DWITH_V4L=OFF 
            -DWITH_1394=OFF
            -DWITH_DC1394=OFF
            -DWITH_FFMPEG:BOOL=TRUE
            -DOPENCV_FFMPEG_USE_FIND_PACKAGE=ON
            -DWITH_MSMF:BOOL=FALSE
            -DWITH_IPP:BOOL=FALSE
            -DWITH_OBSENSOR=OFF
            -DWITH_GTK:BOOL=FALSE
            -DWITH_QT:BOOL=OFF
            -DWITH_CAIRO:BOOL=FALSE
            -DWITH_PNG:BOOL=TRUE
            -DWITH_GSTREAMER:BOOL=OFF
            -DWITH_CAROTENE:BOOL=FALSE
            -DWITH_GPHOTO2=OFF
            -DWITH_XINE=OFF
            -DBUILD_PERF_TESTS:BOOL=FALSE
            -DBUILD_opencv_apps:BOOL=FALSE
            -DBUILD_opencv_java:BOOL=FALSE
            -DBUILD_opencv_python:BOOL=OFF
            -DBUILD_opencv_objdetect:BOOL=ON
            -DBUILD_opencv_dnn:BOOL=OFF
            -DWITH_VA:BOOL=ON
            -DBUILD_opencv_ml:BOOL=OFF
            -DBUILD_opencv_stitching:BOOL=OFF
            -DBUILD_opencv_flann:BOOL=ON
            -DWITH_WEBP=OFF
            -DBUILD_PNG:BOOL=OFF
            -DBUILD_ZLIB:BOOL=OFF
            -DBUILD_PROTOBUF:BOOL=OFF
            -DWITH_JPEG:BOOL=ON
            -DBUILD_JPEG:BOOL=ON
            -DENABLE_LIBJPEG_TURBO_SIMD:BOOL=OFF
            -DBUILD_OPENJPEG:BOOL=OFF
            -DWITH_OPENJPEG:BOOL=OFF
            -DBUILD_JASPER:BOOL=OFF
            -DBUILD_opencv_python3=OFF
            -DBUILD_opencv_python2=OFF
            -DWITH_JASPER:BOOL=OFF
            -DBUILD_opencv_world:BOOL=OFF
            -DBUILD_opencv_gapi=ON
            -DBUILD_WITH_STATIC_CRT:BOOL=${COMMONS_OPENCV_STATIC_CRT}
            -DBUILD_FAT_JAVA_LIB=OFF
            -DBUILD_TIFF=ON
            -DWITH_OPENCL=ON
            -DWITH_OPENEXR=OFF
            -DWITH_PROTOBUF:BOOL=OFF
            -DENABLE_PRECOMPILED_HEADERS=${OPENCV_USE_PCH}
            -DCMAKE_BUILD_TYPE=Release
            -DCMAKE_CONFIGURATION_TYPES:STRING=Release
            -DOPENCV_ENABLE_NONFREE=OFF
            -DWITH_FFTW=OFF
            -DPKG_CONFIG_USE_STATIC_LIBS=ON
            -DWITH_AVIF=OFF
            -DWITH_HEIF=OFF
    )
            #-DCMAKE_CONFIGURATION_TYPES:STRING=Debug;Release
endif()
    set(OPENCV_CMAKE_ARGS ${OPENCV_CMAKE_ARGS} 
                ${COMMONS_subproject_CMAKE_ARGS}
                -DCMAKE_CXX_FLAGS:STRING=${OPENCV_CXX_FLAGS}
                -DCMAKE_C_FLAGS:STRING=${OPENCV_C_FLAGS}
                -DCMAKE_BUILD_TYPE:STRING=${COMMONS_CMAKE_BUILD_TYPE}
                -DCMAKE_EXE_LINKER_FLAGS=${CMAKE_EXE_LINKER_FLAGS}
                "-DCMAKE_PREFIX_PATH:PATH=${CMAKE_SOURCE_DIR}/cmake;${CMAKE_PREFIX_PATH}"
                "-DCMAKE_INSTALL_PREFIX:PATH=${CMAKE_BINARY_DIR}/opencv_install"
                -DCMAKE_DEBUG_POSTFIX=
                ${OPENCV_EXTRA_FLAGS})

    if(EMSCRIPTEN AND NOT COMMONS_NO_PYTHON)
        list(APPEND OPENCV_CMAKE_ARGS -DBUILD_opencv_python_bindings_generator=ON
            -DOPENCV_SKIP_PYTHON_LOADER=ON "-DPYTHON_DEFAULT_EXECUTABLE=${Python_EXECUTABLE}")
    endif()
    if(WIN32)
        list(APPEND OPENCV_CMAKE_ARGS
            -DVIDEOIO_PLUGIN_LIST=ffmpeg
            -DOpenCV_ARCH:STRING=${OpenCV_ARCH}
            -DOpenCV_RUNTIME:STRING=${OpenCV_RUNTIME})
    endif()

    set(COMMONS_OPENCV_VERSION "4.14.0")
    if(APPLE)
        message(STATUS "CMAKE_SYSTEM_PROCESSOR = ${CMAKE_SYSTEM_PROCESSOR}")
        if(NOT ${CMAKE_SYSTEM_PROCESSOR} MATCHES "x86_64")
            message(STATUS "ARM?")
        else()
            message(STATUS "x86_64 macos")
        endif()
    endif()
    STRING(REPLACE "." "" COMMONS_OPENCV_VERSION_NO_DOTS ${COMMONS_OPENCV_VERSION})
    message(STATUS "Commons using opencv version ${COMMONS_OPENCV_VERSION_NO_DOTS}")

    set(OCV_CMAKE_BUILD_TYPE Release) #COMMONS_CMAKE_BUILD_TYPE

    if(UNIX)
        #message(STATUS "Using custom configure command CONFIGURE_COMMAND ${CMAKE_COMMAND} -E env PKG_CONFIG_PATH=${PKG_CONFIG_PATH}/pkgconfig LD_LIBRARY_PATH=$CONDA_PREFIX/lib PKG_CONFIG_LIBDIR=$CONDA_PREFIX/lib ${CMAKE_COMMAND} -DCMAKE_BUILD_TYPE=${OCV_CMAKE_BUILD_TYPE} -G ${CMAKE_GENERATOR} ${OPENCV_CMAKE_ARGS} ${CMAKE_BINARY_DIR}/opencv/src/CustomOpenCV")
        ExternalProject_add(CustomOpenCV
            PREFIX ${CMAKE_BINARY_DIR}/opencv
            GIT_REPOSITORY  https://github.com/opencv/opencv.git
            GIT_TAG ${COMMONS_OPENCV_VERSION}
            GIT_CONFIG core.longpaths=true
            GIT_SHALLOW TRUE
            GIT_PROGRESS TRUE
            CONFIGURE_COMMAND ${CMAKE_COMMAND} -E env PKG_CONFIG_PATH=${PKG_CONFIG_PATH}/pkgconfig LD_LIBRARY_PATH=$CONDA_PREFIX/lib PKG_CONFIG_LIBDIR=$CONDA_PREFIX/lib ${CMAKE_COMMAND} -DCMAKE_BUILD_TYPE=${OCV_CMAKE_BUILD_TYPE} -G ${CMAKE_GENERATOR} ${OPENCV_CMAKE_ARGS} ${CMAKE_BINARY_DIR}/opencv/src/CustomOpenCV
            BUILD_COMMAND ${CMAKE_COMMAND} -E env PKG_CONFIG_PATH=${PKG_CONFIG_PATH}/pkgconfig LD_LIBRARY_PATH=$CONDA_PREFIX/lib PKG_CONFIG_LIBDIR=$CONDA_PREFIX/lib ${CMAKE_COMMAND} --build . --config ${OCV_CMAKE_BUILD_TYPE}
            INSTALL_COMMAND ${CMAKE_COMMAND} -E env PKG_CONFIG_PATH=${PKG_CONFIG_PATH}/pkgconfig LD_LIBRARY_PATH=$CONDA_PREFIX/lib PKG_CONFIG_LIBDIR=$CONDA_PREFIX/lib ${CMAKE_COMMAND} --build . --config ${OCV_CMAKE_BUILD_TYPE} --target install
            CMAKE_ARGS
            ${OPENCV_CMAKE_ARGS})
    else()
        ExternalProject_add(CustomOpenCV
            PREFIX ${CMAKE_BINARY_DIR}/opencv
            GIT_REPOSITORY  https://github.com/opencv/opencv.git
            GIT_TAG ${COMMONS_OPENCV_VERSION}
            GIT_CONFIG core.longpaths=true
            GIT_SHALLOW TRUE
            GIT_PROGRESS TRUE
            CMAKE_ARGS
            ${OPENCV_CMAKE_ARGS})
    endif()

    if(TARGET libpng_custom)
        add_dependencies(CustomOpenCV libpng_custom)
        if((CMAKE_SYSTEM_NAME STREQUAL "Linux" OR EMSCRIPTEN) AND CMAKE_GENERATOR MATCHES "^Ninja")
            ExternalProject_Add_StepDependencies(CustomOpenCV configure libpng_custom)
        endif()
    endif()
    if(TARGET Z_LIB)
        add_dependencies(CustomOpenCV Z_LIB)
        if((CMAKE_SYSTEM_NAME STREQUAL "Linux" OR EMSCRIPTEN) AND CMAKE_GENERATOR MATCHES "^Ninja")
            ExternalProject_Add_StepDependencies(CustomOpenCV configure Z_LIB)
        endif()
    endif()

    if(APPLE)
        set(CMAKE_PREFIX_PATH ${CMAKE_BINARY_DIR}/opencv_install/lib/cmake/opencv4/ ${CMAKE_PREFIX_PATH})
        set(OpenCV_DIR ${CMAKE_BINARY_DIR}/opencv_install/)
    elseif(UNIX)
        set(CMAKE_PREFIX_PATH ${CMAKE_BINARY_DIR}/opencv_install/share/OpenCV/ ${CMAKE_PREFIX_PATH})
        set(OpenCV_DIR ${CMAKE_BINARY_DIR}/opencv_install/)
    else()
        set(CMAKE_PREFIX_PATH ${CMAKE_BINARY_DIR}/opencv_install/ ${CMAKE_PREFIX_PATH})
        set(OpenCV_DIR ${CMAKE_BINARY_DIR}/opencv_install/)
    endif()
	
	message(STATUS "OPENCV_EXTRA_FLAGS = ${OPENCV_EXTRA_FLAGS}")
    message(STATUS "OPENCVDIR = ${OpenCV_DIR}")
    
    set(OpenCV_LIB_PATH "")
    if (${CMAKE_SYSTEM_NAME} MATCHES "Emscripten")
        set(OpenCV_LIBS opencv_core opencv_imgproc opencv_imgcodecs opencv_flann opencv_photo opencv_video opencv_videoio opencv_highgui opencv_features2d opencv_calib3d)
        set(OpenCV_LIBS ${OpenCV_LIBS} opencv_core libjpeg-turbo libwebp ${FFMPEG_LIBRARIES})
    elseif(WIN32)
        math (EXPR MSVC_TOOLSET_MAJOR "${MSVC_VERSION}/10")
        message(STATUS "CMAKE_GENERATOR_TOOLSET ${MSVC_TOOLSET_MAJOR} ${CMAKE_GENERATOR} ${OpenCV_RUNTIME}")
        message("Including OpenCV lib path: ${CMAKE_BINARY_DIR}/opencv_install/${OpenCV_ARCH}/${OpenCV_RUNTIME}/staticlib")
        set(OpenCV_LIB_PATH ${CMAKE_BINARY_DIR}/opencv_install/${OpenCV_ARCH}/${OpenCV_RUNTIME}/staticlib)
        link_directories(${OpenCV_LIB_PATH})
        set(OpenCV_LIBS opencv_core${COMMONS_OPENCV_VERSION_NO_DOTS} opencv_imgproc${COMMONS_OPENCV_VERSION_NO_DOTS} opencv_imgcodecs${COMMONS_OPENCV_VERSION_NO_DOTS} opencv_video${COMMONS_OPENCV_VERSION_NO_DOTS} opencv_videoio${COMMONS_OPENCV_VERSION_NO_DOTS} opencv_highgui${COMMONS_OPENCV_VERSION_NO_DOTS} 
            opencv_features2d${COMMONS_OPENCV_VERSION_NO_DOTS} opencv_flann${COMMONS_OPENCV_VERSION_NO_DOTS} opencv_calib3d${COMMONS_OPENCV_VERSION_NO_DOTS} 
            libjpeg-turbo ittnotify ade libtiff ${FFMPEG_LIBRARIES})
    else()
        # Raw static archives must precede their OpenCV and codec dependencies.
        set(OpenCV_LIBS opencv_highgui opencv_videoio opencv_imgcodecs opencv_video opencv_photo opencv_calib3d opencv_features2d opencv_flann opencv_imgproc opencv_core)
		set(OpenCV_LIBS ${OpenCV_LIBS} ittnotify ade ${FFMPEG_LIBRARIES})
		if(APPLE)
			set(OpenCV_LIBS ${OpenCV_LIBS} libtiff libjpeg-turbo)
		else()
			# Raw OpenCV archives need their dependencies in the same list for link-order inference.
			set(OpenCV_LIBS ${OpenCV_LIBS} libtiff libjpeg-turbo ${PNG_LIBRARY} ${ZLIB_LIBRARY} ${CMAKE_DL_LIBS}) #raw1394 usb-1.0 udev glib-2.0)
	#		set(OpenCV_LIBS ${OpenCV_LIBS} opencv_stitching opencv_photo)
		endif()
        message(STATUS "OpencvLIBS = ${OpenCV_LIBS}")
    endif()

    file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/opencv_install/include)
        file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/opencv_install/include/opencv4)
    target_include_directories(Commons::OpenCV INTERFACE
        "$<BUILD_INTERFACE:${CMAKE_BINARY_DIR}/opencv_install/include>"
        "$<BUILD_INTERFACE:${CMAKE_BINARY_DIR}/opencv_install/include/opencv4>")
    
    message(STATUS "Find OpenCV ${OpenCV_DIR} ${COMMONS_OPENCV_VERSION}")
	find_package(OpenCV ${COMMONS_OPENCV_VERSION} PATHS ${OpenCV_DIR} NO_DEFAULT_PATH)
	if(OpenCV_FOUND)
		set(OpenCV_LIBS ${OpenCV_LIBRARIES})
		message(STATUS "Found opencv at ${OpenCV_INSTALL_PATH}, using its config.cmake")
	endif()
    
    if(UNIX)
        target_include_directories(Commons::OpenCV INTERFACE ${CMAKE_BINARY_DIR}/opencv_install/include/opencv4 )
    else()
        target_include_directories(Commons::OpenCV INTERFACE ${CMAKE_BINARY_DIR}/opencv_install/include )
    endif()

    if (${CMAKE_SYSTEM_NAME} MATCHES "Emscripten")
        file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/opencv_install/include/opencv4)
        target_include_directories(Commons::OpenCV INTERFACE
            ${CMAKE_BINARY_DIR}/opencv_install/include/opencv4
        )
    endif()

    message(STATUS "Adding path: ${CMAKE_BINARY_DIR}/opencv_install/lib/opencv4/3rdparty")
    target_link_directories(Commons::OpenCV INTERFACE 
        ${CMAKE_BINARY_DIR}/opencv_install/lib 
        ${CMAKE_BINARY_DIR}/opencv_install/lib/opencv4/3rdparty
        ${OpenCV_LIB_PATH})
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CONDA_PREFIX)
        # Static OpenCV exports bare dependency names such as va and va-drm.
        target_link_directories(Commons::OpenCV INTERFACE "${CONDA_PREFIX}/lib")
    endif()
    
    target_link_libraries(Commons::OpenCV INTERFACE ${OpenCV_LIBS} Commons::LibPNG Commons::LibZ)
    if(APPLE)
        find_library(COMMONS_APPLE_OPENCL_FRAMEWORK OpenCL)
        find_library(COMMONS_APPLE_ACCELERATE_FRAMEWORK Accelerate)
        if(NOT COMMONS_APPLE_OPENCL_FRAMEWORK OR NOT COMMONS_APPLE_ACCELERATE_FRAMEWORK)
            message(FATAL_ERROR
                "Custom OpenCV on macOS requires the OpenCL and Accelerate frameworks. "
                "OpenCL='${COMMONS_APPLE_OPENCL_FRAMEWORK}', "
                "Accelerate='${COMMONS_APPLE_ACCELERATE_FRAMEWORK}'."
            )
        endif()
        target_link_libraries(Commons::OpenCV INTERFACE
            "${COMMONS_APPLE_OPENCL_FRAMEWORK}"
            "${COMMONS_APPLE_ACCELERATE_FRAMEWORK}"
        )
    endif()
    add_dependencies(Commons::OpenCV CustomOpenCV)
    message(STATUS "OpenCV: ${OpenCV_LIBS}")
    set(OpenCV_LIBS Commons::OpenCV)
    set(_commons_opencv_provider "custom")
    set(_commons_opencv_version "${COMMONS_OPENCV_VERSION}")
    set(_commons_opencv_path "${CMAKE_BINARY_DIR}/opencv_install")

    if(APPLE)
        # make directories to avoid warning messages in Xcode
        message(STATUS "Making directories at ${CMAKE_BINARY_DIR}/opencv_install/lib/RelWithDebInfo")
        file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/opencv_install/lib/RelWithDebInfo")
        file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/opencv_install/lib/Release")
        file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/opencv_install/lib/Debug")

        file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/opencv_install/lib/opencv4/3rdparty/RelWithDebInfo")
        file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/opencv_install/lib/opencv4/3rdparty/Release")
        file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/opencv_install/lib/opencv4/3rdparty/Debug")
    endif()

endif()

get_property(dirs DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} PROPERTY INCLUDE_DIRECTORIES)
foreach(dir ${dirs})
  message(STATUS "dir='${dir}'")
endforeach()

add_library(Commons::HTTPD INTERFACE IMPORTED GLOBAL)
if(COMMONS_BUILD_HTTPD)
	set(httpd_PREFIX "${CMAKE_BINARY_DIR}/lmhttpd")
	set(httpd_INSTALL_DIR "${CMAKE_BINARY_DIR}/lmhttpd")
	set(httpd_CMAKE_ARGS -DCMAKE_INSTALL_PREFIX=${httpd_INSTALL_DIR})
    message(STATUS "Adding microhttpd")
	ExternalProject_Add(LibMicroHttpd
	  PREFIX ${httpd_PREFIX}
	  URL https://ftp.gnu.org/gnu/libmicrohttpd/libmicrohttpd-0.9.77.tar.gz
	  URL_HASH SHA256=9e7023a151120060d2806a6ea4c13ca9933ece4eacfc5c9464d20edddb76b0a0
	  INSTALL_DIR ${httpd_INSTALL_DIR}
	  CONFIGURE_COMMAND <SOURCE_DIR>/configure --bindir=${httpd_INSTALL_DIR}/lib --prefix=${httpd_INSTALL_DIR}
	  UPDATE_COMMAND ""
	)
    add_custom_command(TARGET LibMicroHttpd POST_BUILD
        COMMAND mkdir -p "${httpd_INSTALL_DIR}/lib/Release")
    add_custom_command(TARGET LibMicroHttpd POST_BUILD
        COMMAND mkdir -p "${httpd_INSTALL_DIR}/lib/Debug")

    target_link_libraries(Commons::HTTPD INTERFACE microhttpd)

	message(STATUS "HTTPD dir ${httpd_INSTALL_DIR}/lib")
    file(MAKE_DIRECTORY "${httpd_INSTALL_DIR}/include")
    
    target_compile_definitions(Commons::HTTPD INTERFACE WITH_MHD=true)
    target_include_directories(Commons::HTTPD INTERFACE
      "$<BUILD_INTERFACE:${httpd_INSTALL_DIR}/include>"
      "$<INSTALL_INTERFACE:${httpd_INSTALL_DIR}/lib>"
    )
    set_target_properties(Commons::HTTPD PROPERTIES
      IMPORTED_LOCATION "microhttpd"
      TARGET_INCLUDE_DIRECTORIES "${httpd_INSTALL_DIR}/include"
      TARGET_LINK_DIRECTORIES "${httpd_INSTALL_DIR}/lib"
    )
    add_dependencies(Commons::HTTPD LibMicroHttpd)

else()
    target_compile_definitions(Commons::HTTPD INTERFACE WITH_MHD=false)
endif()

add_library(commons_icu INTERFACE)
if(CMAKE_SYSTEM_NAME STREQUAL "Emscripten")
    target_compile_options(commons_icu INTERFACE --use-port=icu)
    target_link_options(commons_icu INTERFACE --use-port=icu)
else()
    find_package(ICU REQUIRED COMPONENTS uc i18n)
    target_link_libraries(commons_icu INTERFACE ${ICU_LIBRARIES})
    target_include_directories(commons_icu INTERFACE ${ICU_INCLUDE_DIRS})
endif()
set_target_properties(commons_icu PROPERTIES EXPORT_NAME ICU)
add_library(Commons::ICU ALIAS commons_icu)

include_directories(${CMAKE_CURRENT_SOURCE_DIR})
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/cnpy)

if(APPLE)
    # make directories to avoid warning messages in Xcode
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/cnpy")
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/cnpy/RelWithDebInfo")
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/cnpy/Release")
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/cnpy/Debug")
endif()


add_subdirectory(common)
if(COMMONS_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()

if(POLICY CMP0114)
  cmake_policy(POP)
endif()

if(DEFINED TREX_CONFIGURE AND NOT TREX_CONFIGURE STREQUAL "")
    set(_commons_effective_profile "${TREX_CONFIGURE} (explicit)")
elseif(COMMONS_BUILD_OPENCV AND COMMONS_BUILD_PNG AND COMMONS_BUILD_ZIP AND COMMONS_BUILD_ZLIB)
    set(_commons_effective_profile "buildall (default/individual switches)")
elseif(NOT COMMONS_BUILD_OPENCV AND NOT COMMONS_BUILD_PNG AND NOT COMMONS_BUILD_ZIP AND NOT COMMONS_BUILD_ZLIB)
    set(_commons_effective_profile "minimal (individual switches)")
else()
    set(_commons_effective_profile "mixed (individual switches)")
endif()

message(STATUS "[TREX DEPENDENCIES] Effective profile: ${_commons_effective_profile}")
message(STATUS "[TREX DEPENDENCIES] OpenCV: provider=${_commons_opencv_provider}, version=${_commons_opencv_version}, path=${_commons_opencv_path}")
message(STATUS "[TREX DEPENDENCIES] libpng: provider=${_commons_png_provider}, version=${_commons_png_version}, path=${_commons_png_path}")
message(STATUS "[TREX DEPENDENCIES] libzip: provider=${_commons_libzip_provider}, version=${_commons_libzip_version}, path=${_commons_libzip_path}")
message(STATUS "[TREX DEPENDENCIES] zlib: provider=${_commons_zlib_provider}, version=${_commons_zlib_version}, path=${_commons_zlib_path}")
message(STATUS "[TREX DEPENDENCIES] FFmpeg: provider=${_commons_ffmpeg_provider}, version=${_commons_ffmpeg_version}, path=${_commons_ffmpeg_path}")
if(MSVC)
    message(STATUS "[TREX DEPENDENCIES] MSVC runtime: ${CMAKE_MSVC_RUNTIME_LIBRARY}")
endif()

set(COMMONS_INSTALL_BINARY_TARGETS commons)
set(COMMONS_INSTALL_EXPORT_ONLY_TARGETS
    commons_misc
    commons_file
    commons_processing
    commons_video
    commons_gui
    commons_all
    commons_icu
)
if(COMMONS_SPLIT_SHARED_LIBS AND TREX_ENABLE_SHARED_INTERNAL_LIBS)
    set(COMMONS_INSTALL_BINARY_TARGETS
        commons_misc
        commons_file
        commons_processing
        commons_video
        commons_gui
    )
    list(REMOVE_ITEM COMMONS_INSTALL_EXPORT_ONLY_TARGETS
        commons_misc
        commons_file
        commons_processing
        commons_video
        commons_gui
    )
    if(COMMONS_ENABLE_MODULES)
        list(APPEND COMMONS_INSTALL_BINARY_TARGETS commons)
    else()
        list(APPEND COMMONS_INSTALL_EXPORT_ONLY_TARGETS commons)
    endif()
endif()

if(COMMONS_ENABLE_MODULES AND NOT CMAKE_VERSION VERSION_LESS "3.28.0")
    install(TARGETS ${COMMONS_INSTALL_BINARY_TARGETS}
        EXPORT "commonsTargets"
        ARCHIVE DESTINATION lib COMPONENT libs
        RUNTIME DESTINATION bin COMPONENT libs
        LIBRARY DESTINATION lib COMPONENT libs
        INCLUDES DESTINATION include
        FILE_SET commons_modules DESTINATION include/commons/modules COMPONENT devel
    )
else()
    install(TARGETS ${COMMONS_INSTALL_BINARY_TARGETS}
        EXPORT "commonsTargets"
        ARCHIVE DESTINATION lib COMPONENT libs
        RUNTIME DESTINATION bin COMPONENT libs
        LIBRARY DESTINATION lib COMPONENT libs
        INCLUDES DESTINATION include
    )
endif()

install(TARGETS ${COMMONS_INSTALL_EXPORT_ONLY_TARGETS}
    EXPORT "commonsTargets"
)

install(
    EXPORT commonsTargets
    FILE commonsTargets.cmake
    NAMESPACE Commons::
    DESTINATION lib/cmake/commons
)

if(COMMONS_SPLIT_SHARED_LIBS AND TREX_ENABLE_SHARED_INTERNAL_LIBS)
    target_include_directories(commons_gui PUBLIC "$<BUILD_INTERFACE:${dialogs_SOURCE_DIR}>")
    if(COMMONS_ENABLE_MODULES)
        target_include_directories(commons PRIVATE "$<BUILD_INTERFACE:${dialogs_SOURCE_DIR}>")
    endif()
else()
    target_include_directories(commons PUBLIC "$<BUILD_INTERFACE:${dialogs_SOURCE_DIR}>")
endif()
message(STATUS "portable-file-dialogs: ${dialogs_SOURCE_DIR}")

if(WIN32)
    if(COMMONS_BUILD_OPENCV)
        install(
            FILES
            "${OpenCV_LIB_PATH}/../bin/opencv_videoio_ffmpeg${COMMONS_OPENCV_VERSION_NO_DOTS}_64.dll" DESTINATION bin)
    endif()
endif()

set(COMMONS_BUILD_EXPORT_TARGETS
    ${COMMONS_INSTALL_BINARY_TARGETS}
    ${COMMONS_INSTALL_EXPORT_ONLY_TARGETS}
    cnpy
    imgui
    glaze_glaze
    ${pybind11_LIBRARY}
)
list(REMOVE_DUPLICATES COMMONS_BUILD_EXPORT_TARGETS)
export(TARGETS ${COMMONS_BUILD_EXPORT_TARGETS} NAMESPACE Commons FILE commons.cmake EXPORT_LINK_INTERFACE_LIBRARIES )
