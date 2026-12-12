include("${CMAKE_CURRENT_LIST_DIR}/../CMakeModules/CommonsMacOSVersion.cmake")

set(RESOURCES_ADDED "")

include(${CMAKE_CURRENT_SOURCE_DIR}/CommonsSources.cmake)

set(HDRS ${COMMONS_PUBLIC_HEADERS})
set(SRCS ${COMMONS_CPP_SOURCES})
if(EMSCRIPTEN)
    set(browser_content_lock "${CMAKE_CURRENT_LIST_DIR}/misc/emscripten/browser-content.lock")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${browser_content_lock}")
    file(STRINGS "${browser_content_lock}" browser_content_release)
    separate_arguments(browser_content_release UNIX_COMMAND "${browser_content_release}")
    list(GET browser_content_release 0 browser_content_tag)
    list(GET browser_content_release 1 browser_content_sha256)
    FetchContent_Declare(wasm_browser_content
        URL "https://github.com/mooch443/wasm-torch-runtime/releases/download/${browser_content_tag}/wasm-browser-content.tar.gz"
        URL_HASH "SHA256=${browser_content_sha256}")
    FetchContent_MakeAvailable(wasm_browser_content)
    include("${wasm_browser_content_SOURCE_DIR}/BrowserContent.cmake")
    list(APPEND SRCS "${wasm_browser_content_SOURCE_DIR}/src/WebContent.cpp")
endif()
set(COMMONS_MODULE_FILES ${COMMONS_MODULE_INTERFACE_UNITS})

if(COMMONS_FOR_JS AND NOT WITH_FFMPEG)
    list(REMOVE_ITEM SRCS video/FFmpegVideoCapture.cpp video/VideoSource.cpp)
    list(REMOVE_ITEM HDRS video/FFmpegVideoCapture.h video/VideoSource.h)
endif()

if(TREX_ENABLE_SHARED_INTERNAL_LIBS)
    set(COMMONS_LIBRARY_TYPE SHARED)
else()
    set(COMMONS_LIBRARY_TYPE STATIC)
endif()

file(GLOB HASH_HDR ${CMAKE_CURRENT_SOURCE_DIR}/../flat_hash_map/*.hpp)

message(STATUS "hash_map: ${HASH_HDR} ${CMAKE_CURRENT_SOURCE_DIR}/../flat_hash_map")

if(APPLE AND CMAKE_CXX_COMPILER_ID MATCHES "^(Apple)?Clang$" AND METAL_LIBRARY)
    set(SRCS ${SRCS} gui/MetalImpl.mm file/ask_for_permission.mm)
    # after add_executable() or target_sources() for your target…
    set_source_files_properties(
        gui/MetalImpl.mm
        PROPERTIES SKIP_PRECOMPILE_HEADERS ON
    )
    set_source_files_properties(
        file/ask_for_permission.mm
        PROPERTIES SKIP_PRECOMPILE_HEADERS ON
    )
else()
    message(STATUS "Skipping metal implementation")
endif()

if(APPLE)
   set(SRCS ${SRCS} gui/MacProgressBar.mm)
   set_source_files_properties(
        gui/MacProgressBar.mm
        PROPERTIES SKIP_PRECOMPILE_HEADERS ON
    )
   message(STATUS "Adding MacProgressBar")
endif()

if(NOT COMMONS_BUILD_HTTPD)
    list(REMOVE_ITEM HDRS http/httpd.h)
    list(REMOVE_ITEM SRCS http/httpd.cpp)
    list(REMOVE_ITEM COMMONS_MODULE_FILES modules/commons.http.cppm)
endif()

if(COMMONS_ENABLE_MODULES)
    if(${CMAKE_VERSION} VERSION_LESS "3.28.0")
        message(FATAL_ERROR "COMMONS_ENABLE_MODULES requires CMake 3.28 or newer.")
    endif()

    if(NOT CMAKE_GENERATOR MATCHES "^(Ninja|Ninja Multi-Config|Visual Studio 17 2022)$")
        message(FATAL_ERROR
            "COMMONS_ENABLE_MODULES is not supported with the '${CMAKE_GENERATOR}' generator. "
            "Current CMake C++ module support requires Ninja, Ninja Multi-Config, or Visual Studio 17 2022. "
            "Use -G Ninja (or disable COMMONS_ENABLE_MODULES)."
        )
    endif()

    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU" AND NOT COMMONS_ENABLE_EXPERIMENTAL_GCC_MODULES)
        message(FATAL_ERROR "COMMONS_ENABLE_MODULES is experimental on GCC. Reconfigure with -DCOMMONS_ENABLE_EXPERIMENTAL_GCC_MODULES=ON or use the legacy header build.")
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU")
        message(WARNING "Building commons modules with GCC in experimental mode.")
    endif()
endif()

# to include generated moc headers, since they are generated in binary dir
set(CMAKE_INCLUDE_CURRENT_DIR ON)

# Output ICU variables for debugging
message(STATUS "Found ICU:")
message(STATUS "  ICU_VERSION: ${ICU_VERSION}")
message(STATUS "  ICU_LIBRARIES: ${ICU_LIBRARIES}")
message(STATUS "  ICU_INCLUDE_DIRS: ${ICU_INCLUDE_DIRS}")

set(COMMONS_FILE_CPP_SOURCES ${SRCS})
list(FILTER COMMONS_FILE_CPP_SOURCES INCLUDE REGEX "^file/")

set(COMMONS_PROCESSING_CPP_SOURCES ${SRCS})
list(FILTER COMMONS_PROCESSING_CPP_SOURCES INCLUDE REGEX "^processing/")

set(COMMONS_VIDEO_CPP_SOURCES ${SRCS})
list(FILTER COMMONS_VIDEO_CPP_SOURCES INCLUDE REGEX "^video/")

set(COMMONS_GUI_CPP_SOURCES ${SRCS})
list(FILTER COMMONS_GUI_CPP_SOURCES INCLUDE REGEX "^gui/")
if(COMMONS_BUILD_HTTPD)
    list(APPEND COMMONS_GUI_CPP_SOURCES http/httpd.cpp)
endif()

if(APPLE AND CMAKE_CXX_COMPILER_ID MATCHES "^(Apple)?Clang$" AND METAL_LIBRARY)
    list(APPEND COMMONS_FILE_CPP_SOURCES file/ask_for_permission.mm)
endif()

set(COMMONS_MISC_CPP_SOURCES ${SRCS})
list(REMOVE_ITEM COMMONS_MISC_CPP_SOURCES
    ${COMMONS_FILE_CPP_SOURCES}
    ${COMMONS_PROCESSING_CPP_SOURCES}
    ${COMMONS_VIDEO_CPP_SOURCES}
    ${COMMONS_GUI_CPP_SOURCES}
)

set(COMMONS_TYPES_MODULE_FILES
    modules/commons.types.cppm
)
set(COMMONS_MISC_MODULE_FILES
    modules/commons.misc.cppm
)
set(COMMONS_FILE_MODULE_FILES
    modules/commons.file.cppm
)
set(COMMONS_PROCESSING_MODULE_FILES
    modules/commons.processing.cppm
)
set(COMMONS_VIDEO_MODULE_FILES
    modules/commons.video.cppm
)
set(COMMONS_GUI_MODULE_FILES
    modules/commons.gui.cppm
    modules/commons.gui.dyn.cppm
)
if(COMMONS_BUILD_HTTPD)
    list(APPEND COMMONS_GUI_MODULE_FILES modules/commons.http.cppm)
endif()
set(COMMONS_ALL_MODULE_FILES
    modules/commons.cppm
)

set(COMMONS_CAN_REUSE_PCH_ACROSS_TARGETS OFF)
if(CMAKE_GENERATOR MATCHES "^(Ninja|Ninja Multi-Config|Unix Makefiles|MinGW Makefiles|NMake Makefiles)$")
    set(COMMONS_CAN_REUSE_PCH_ACROSS_TARGETS ON)
endif()
set(COMMONS_CAN_REUSE_PCH_ACROSS_TARGETS "${COMMONS_CAN_REUSE_PCH_ACROSS_TARGETS}" CACHE INTERNAL
    "Whether the active generator supports reliable cross-target PCH reuse.")

function(commons_configure_target target)
    # Optional 2nd positional arg: name of target to REUSE_FROM for the precompiled header.
    # If omitted, this target compiles and owns the PCH.
    set(_pch_reuse_from "${ARGV1}")

    target_compile_features(${target} PUBLIC cxx_std_23)
    target_include_directories(${target} PUBLIC
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>"
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/../flat_hash_map>"
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/../robin-hood-hashing/src/include>")
    if(EMSCRIPTEN)
        target_include_directories(${target} PRIVATE "${wasm_browser_content_SOURCE_DIR}/include")
    endif()

    if(NOT COMMONS_ENABLE_MODULES)
        target_include_directories(${target} PUBLIC "$<INSTALL_INTERFACE:include/commons>")
    endif()

    if(COMMONS_LIBRARY_TYPE STREQUAL "SHARED")
        target_compile_definitions(${target} PRIVATE COMMONS_EXPORTS)
        target_compile_definitions(${target} PUBLIC COMMONS_IS_SHARED_LIBRARY=1)
        if(WIN32)
            set_target_properties(${target} PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON)
        endif()
    else()
        target_compile_definitions(${target} PUBLIC COMMONS_IS_SHARED_LIBRARY=0)
    endif()

    if(APPLE AND TREX_ENABLE_SHARED_INTERNAL_LIBS)
        set_target_properties(${target} PROPERTIES
            CXX_VISIBILITY_PRESET default
            C_VISIBILITY_PRESET default
            VISIBILITY_INLINES_HIDDEN OFF
            # Post-build dylib aliases and fonts do not produce compilation inputs for consumers.
            XCODE_ATTRIBUTE_EAGER_COMPILATION_ALLOW_SCRIPTS YES
        )
        target_compile_options(${target} PRIVATE -fvisibility=default)
        # Keep Apple defaults for undefined symbols so unresolved references
        # still fail the link without emitting deprecated linker warnings.
    endif()

    if(NOT COMMONS_ENABLE_MODULES AND NOT COMMONS_DONT_USE_PCH)
        if(_pch_reuse_from AND COMMONS_CAN_REUSE_PCH_ACROSS_TARGETS)
            target_precompile_headers(${target} REUSE_FROM ${_pch_reuse_from})
        else()
            if(XCODE)
                target_precompile_headers(${target} PRIVATE commons.pc.h)
            else()
                target_precompile_headers(${target} PUBLIC commons.pc.h)
            endif()
        endif()
    endif()
endfunction()

function(commons_register_public_target target export_name)
    set_target_properties(${target} PROPERTIES EXPORT_NAME ${export_name})
    if(NOT TARGET Commons::${export_name})
        add_library(Commons::${export_name} ALIAS ${target})
    endif()
endfunction()

function(commons_attach_modules target)
    if(NOT COMMONS_ENABLE_MODULES)
        return()
    endif()

    if(ARGN)
        target_sources(${target}
            PUBLIC
                FILE_SET commons_modules TYPE CXX_MODULES
                BASE_DIRS ${CMAKE_CURRENT_SOURCE_DIR}
                FILES ${ARGN}
        )
    endif()
endfunction()

function(commons_link_layer_external_dependencies target layer visibility)
    if(layer STREQUAL "misc" OR layer STREQUAL "monolith")
        target_link_libraries(${target} ${visibility}
            glaze::glaze
            Commons::OpenCV
            cnpy
            Commons::ICU
        )
        if(WIN32)
            target_link_libraries(${target} ${visibility} shell32)
        endif()
        if(CMAKE_CXX_COMPILER_ID MATCHES "GNU")
            target_link_libraries(${target} ${visibility} atomic pthread m)
        endif()
    endif()

    if(layer STREQUAL "file" OR layer STREQUAL "monolith")
        target_link_libraries(${target} ${visibility} Commons::LibPNG)
    endif()

    if(layer STREQUAL "video" OR layer STREQUAL "monolith")
        target_link_libraries(${target} ${visibility} Commons::FFMPEG)
    endif()

    if(layer STREQUAL "gui" OR layer STREQUAL "monolith")
        target_link_libraries(${target} ${visibility}
            Commons::IMGUI
            Commons::GLFW
            Commons::OpenGL
        )
        if(COMMONS_BUILD_HTTPD)
            target_link_libraries(${target} ${visibility} Commons::HTTPD)
        endif()
    endif()
endfunction()

if(COMMONS_SPLIT_SHARED_LIBS AND NOT TREX_ENABLE_SHARED_INTERNAL_LIBS)
    message(STATUS "COMMONS_SPLIT_SHARED_LIBS is ignored because TREX_ENABLE_SHARED_INTERNAL_LIBS is OFF.")
endif()

set(COMMONS_SPLIT_ACTIVE OFF)
if(COMMONS_SPLIT_SHARED_LIBS AND TREX_ENABLE_SHARED_INTERNAL_LIBS)
    set(COMMONS_SPLIT_ACTIVE ON)
endif()

if(COMMONS_SPLIT_ACTIVE)
    add_library(commons_misc ${COMMONS_LIBRARY_TYPE} ${COMMONS_MISC_CPP_SOURCES} ${HDRS} ${HASH_HDR})
    commons_configure_target(commons_misc)
    commons_link_layer_external_dependencies(commons_misc misc PUBLIC)
    commons_attach_modules(commons_misc ${COMMONS_TYPES_MODULE_FILES} ${COMMONS_MISC_MODULE_FILES})

    add_library(commons_file ${COMMONS_LIBRARY_TYPE} ${COMMONS_FILE_CPP_SOURCES} ${HDRS} ${HASH_HDR})
    commons_configure_target(commons_file commons_misc)
    target_link_libraries(commons_file PUBLIC commons_misc)
    commons_link_layer_external_dependencies(commons_file file PUBLIC)
    commons_attach_modules(commons_file ${COMMONS_FILE_MODULE_FILES})

    add_library(commons_processing ${COMMONS_LIBRARY_TYPE} ${COMMONS_PROCESSING_CPP_SOURCES} ${HDRS} ${HASH_HDR})
    commons_configure_target(commons_processing commons_misc)
    target_link_libraries(commons_processing PUBLIC commons_file)
    commons_attach_modules(commons_processing ${COMMONS_PROCESSING_MODULE_FILES})

    add_library(commons_video ${COMMONS_LIBRARY_TYPE} ${COMMONS_VIDEO_CPP_SOURCES} ${HDRS} ${HASH_HDR})
    commons_configure_target(commons_video commons_misc)
    target_link_libraries(commons_video PUBLIC commons_processing)
    commons_link_layer_external_dependencies(commons_video video PUBLIC)
    commons_attach_modules(commons_video ${COMMONS_VIDEO_MODULE_FILES})

    add_library(commons_gui ${COMMONS_LIBRARY_TYPE} ${COMMONS_GUI_CPP_SOURCES} ${HDRS} ${HASH_HDR})
    commons_configure_target(commons_gui commons_misc)
    target_link_libraries(commons_gui PUBLIC commons_video)
    commons_link_layer_external_dependencies(commons_gui gui PUBLIC)
    commons_attach_modules(commons_gui ${COMMONS_GUI_MODULE_FILES})

    if(COMMONS_ENABLE_MODULES)
        add_library(commons ${COMMONS_LIBRARY_TYPE})
        commons_configure_target(commons commons_misc)
        target_link_libraries(commons PUBLIC commons_gui)
        commons_attach_modules(commons ${COMMONS_ALL_MODULE_FILES})
        set(COMMONS_LIBRARY_NAME commons)
        set(COMMONS_ACTIVE_TARGETS
            commons_misc
            commons_file
            commons_processing
            commons_video
            commons_gui
            commons
        )
    else()
        add_library(commons INTERFACE)
        target_link_libraries(commons INTERFACE commons_gui)
        set(COMMONS_LIBRARY_NAME commons_gui)
        set(COMMONS_ACTIVE_TARGETS
            commons_misc
            commons_file
            commons_processing
            commons_video
            commons_gui
        )
    endif()
else()
    add_library(commons ${COMMONS_LIBRARY_TYPE} ${SRCS} ${HDRS} ${HASH_HDR})
    commons_configure_target(commons)
    commons_link_layer_external_dependencies(commons monolith PUBLIC)
    commons_attach_modules(commons ${COMMONS_MODULE_FILES})
    set(COMMONS_LIBRARY_NAME commons)

    add_library(commons_misc INTERFACE)
    target_link_libraries(commons_misc INTERFACE commons)
    commons_link_layer_external_dependencies(commons_misc misc INTERFACE)

    add_library(commons_file INTERFACE)
    target_link_libraries(commons_file INTERFACE commons_misc)
    commons_link_layer_external_dependencies(commons_file file INTERFACE)

    add_library(commons_processing INTERFACE)
    target_link_libraries(commons_processing INTERFACE commons_file)

    add_library(commons_video INTERFACE)
    target_link_libraries(commons_video INTERFACE commons_processing)
    commons_link_layer_external_dependencies(commons_video video INTERFACE)

    add_library(commons_gui INTERFACE)
    target_link_libraries(commons_gui INTERFACE commons_video)
    commons_link_layer_external_dependencies(commons_gui gui INTERFACE)

    set(COMMONS_ACTIVE_TARGETS commons)
endif()

if(EMSCRIPTEN)
    function(commons_enable_web_content target)
        wasm_browser_content_enable(${target})
        target_link_options(${target} PRIVATE "-Wl,--undefined=commons_download_begin")
    endfunction()
endif()

# Publish which target owns the precompiled header so consumer projects can
# call target_precompile_headers(<target> REUSE_FROM ${COMMONS_PCH_OWNER}) when
# the active generator supports reliable cross-target PCH reuse. Xcode is
# explicitly excluded here: transitive/cross-target PCH usage can produce stale
# incremental builds in consumers (for example test_dyngui after commons_misc
# changes), so Xcode builds keep PCH target-local for correctness.
if(NOT COMMONS_ENABLE_MODULES AND NOT COMMONS_DONT_USE_PCH AND COMMONS_CAN_REUSE_PCH_ACROSS_TARGETS)
    if(COMMONS_SPLIT_ACTIVE)
        # Expose the lowest layer for consumers that have matching flags.
        set(COMMONS_PCH_OWNER "commons_misc" CACHE INTERNAL
            "Target owning commons.pc.h for supported cross-target REUSE_FROM builds.")
    else()
        set(COMMONS_PCH_OWNER "commons" CACHE INTERNAL
            "Target owning commons.pc.h for supported cross-target REUSE_FROM builds.")
    endif()
else()
    set(COMMONS_PCH_OWNER "" CACHE INTERNAL
        "No reusable cross-target PCH owner: modules, PCH, or generator support disabled.")
endif()

add_library(commons_all INTERFACE)
if(COMMONS_SPLIT_ACTIVE AND COMMONS_ENABLE_MODULES)
    target_link_libraries(commons_all INTERFACE commons commons_gui)
elseif(COMMONS_SPLIT_ACTIVE)
    target_link_libraries(commons_all INTERFACE commons)
else()
    target_link_libraries(commons_all INTERFACE commons_gui)
endif()

commons_register_public_target(commons_misc Misc)
commons_register_public_target(commons_file File)
commons_register_public_target(commons_processing Processing)
commons_register_public_target(commons_video Video)
commons_register_public_target(commons_gui Gui)
commons_register_public_target(commons_all All)
set_target_properties(commons PROPERTIES EXPORT_NAME commons)
if(NOT TARGET Commons::commons)
    add_library(Commons::commons ALIAS commons)
endif()

foreach(FILE ${HASH_HDR})
    source_group("hash_map" FILES "${FILE}")
endforeach()

if(NOT COMMONS_ENABLE_MODULES)
    install(FILES ${HASH_HDR} DESTINATION include/commons COMPONENT devel)
    install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/../robin-hood-hashing/src/include/robin_hood.h" DESTINATION include/commons COMPONENT devel)
endif()

foreach(FILE ${SRCS} ${HDRS} ${COMMONS_MODULE_FILES}) 
    # Get the directory of the source file
    get_filename_component(PARENT_DIR "${FILE}" DIRECTORY)

    # Remove common directory prefix to make the group
    string(REPLACE "${CMAKE_CURRENT_SOURCE_DIR}" "" GROUP "${PARENT_DIR}")

    # Make sure we are using windows slashes
    string(REPLACE "/" "\\" GROUP "${GROUP}")

    # Group into "Source Files" and "Header Files"
    if ("${FILE}" MATCHES ".*\\.cpp")
       set(GROUP "${GROUP}")
    elseif("${FILE}" MATCHES ".*\\.cppm")
       set(GROUP "${GROUP}")
    elseif("${FILE}" MATCHES ".*\\.h")
       set(GROUP "${GROUP}")
    endif()

    source_group("${GROUP}" FILES "${FILE}")
endforeach()

option(COMMONS_DONT_USE_PCH OFF)
if(${CMAKE_VERSION} VERSION_LESS "3.16.0")
    message("Please consider to switch to CMake 3.16.0")
endif()

if(APPLE AND CMAKE_CXX_COMPILER_ID MATCHES "^(Apple)?Clang$")
    if(NOT DEFINED COMMONS_MACOS_VERSION OR "${COMMONS_MACOS_VERSION}" STREQUAL "")
        commons_detect_macos_version(COMMONS_MACOS_VERSION)
    endif()

    if(NOT "${COMMONS_MACOS_VERSION}" STREQUAL "")
        foreach(target ${COMMONS_ACTIVE_TARGETS})
            target_compile_definitions(${target} PUBLIC COMMONS_MACOS_VERSION_MAJOR=${COMMONS_MACOS_VERSION_MAJOR})
            target_compile_definitions(${target} PUBLIC COMMONS_MACOS_VERSION_MINOR=${COMMONS_MACOS_VERSION_MINOR})
        endforeach()
        message(STATUS "OSX Major: ${COMMONS_MACOS_VERSION_MAJOR}, Minor: ${COMMONS_MACOS_VERSION_MINOR}")
    endif()
endif()

try_compile(HAVE_CONCEPT_IMPLEMENTATION "${CMAKE_BINARY_DIR}/temp" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_concepts.cpp"
             CXX_STANDARD 23
             CXX_STANDARD_REQUIRED TRUE)
if(${HAVE_CONCEPT_IMPLEMENTATION})
    foreach(target ${COMMONS_ACTIVE_TARGETS})
        target_compile_definitions(${target} PUBLIC HAVE_CONCEPT_IMPLEMENTATION=true)
    endforeach()
    message(STATUS "Setting to true.")
endif()
message(STATUS "HAVE_CONCEPT_IMPLEMENTATION = ${HAVE_CONCEPT_IMPLEMENTATION}")

foreach(target ${COMMONS_ACTIVE_TARGETS})
    if(COMMONS_CONDA_PACKAGE_INSTALL)
        target_compile_definitions(${target} PUBLIC COMMONS_CONDA_PACKAGE_INSTALL=1)
    endif()

    target_compile_definitions(${target} PUBLIC COMMONS_HAS_OPENGL=${CMN_FOUND_OPENGL} COMMONS_PYTHON_EXECUTABLE="${PYTHON_EXECUTABLE}")
    if(COMMONS_NO_PYTHON)
        target_compile_definitions(${target} PUBLIC COMMONS_NO_PYTHON=true)
    else()
        target_compile_definitions(${target} PUBLIC COMMONS_NO_PYTHON=false)
    endif()

    if(CMN_USE_OPENGL2 AND NOT COMMONS_FOR_JS)
        target_compile_definitions(${target} PUBLIC CMN_USE_OPENGL2=true)
    else()
        target_compile_definitions(${target} PUBLIC CMN_USE_OPENGL2=false)
    endif()

    if(APPLE)
        target_compile_options(${target} PRIVATE "-DNS_FORMAT_ARGUMENT(A)=" "-D_Nullable_result=_Nullable")
    endif()
endforeach()

set(RESOURCE_COPY_FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/../fonts
)
set(RESOURCE_COPY_SINGLE_FILES
)

message(STATUS "Copying files ${RESOURCE_COPY_SINGLE_FILES}")
foreach(comp ${RESOURCE_COPY_SINGLE_FILES})
    get_filename_component(comp_s ${comp} NAME)
    add_custom_command(TARGET ${COMMONS_LIBRARY_NAME} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy
                    "${comp}"
                    "$<TARGET_FILE_DIR:${COMMONS_LIBRARY_NAME}>/${comp_s}")
    install(FILES ${comp} DESTINATION bin)
endforeach()

foreach(comp ${RESOURCE_COPY_FILES})
    get_filename_component(comp_s ${comp} NAME)
    add_custom_command(TARGET ${COMMONS_LIBRARY_NAME} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${comp}"
            "$<TARGET_FILE_DIR:${COMMONS_LIBRARY_NAME}>/${comp_s}")
endforeach()
