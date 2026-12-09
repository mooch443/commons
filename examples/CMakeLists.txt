

add_executable(
    test_gui
    test_gui.cpp
)

target_include_directories(test_gui PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../common)
target_link_libraries(test_gui Commons::Gui)

if(PROJECT_IS_TOP_LEVEL)
    set(example_fonts ${PROJECT_SOURCE_DIR}/fonts)
else()
    set(example_fonts ${CMAKE_SOURCE_DIR}/src/fonts)
endif()
set(COMMONS_EXAMPLE_FONTS "${example_fonts}" CACHE PATH "Directory containing the example GUI fonts")

if(COMMONS_FOR_JS)
    configure_file("${PROJECT_SOURCE_DIR}/page.html" "${CMAKE_CURRENT_BINARY_DIR}/test_gui.html" COPYONLY)
    target_link_options(test_gui PRIVATE
        "SHELL:--preload-file \"${COMMONS_EXAMPLE_FONTS}@/fonts\""
        "SHELL:--preload-file \"${CMAKE_CURRENT_SOURCE_DIR}/test_gui.json@/test_gui.json\"")
    target_compile_options(test_gui PRIVATE -pthread)
endif()

if(COMMONS_BUILD_LAYOUT_PREVIEW)
    add_executable(layout_preview layout_preview.cpp)
    target_link_libraries(layout_preview PRIVATE Commons::Gui)
    set(layout_preview_image "${CMAKE_CURRENT_SOURCE_DIR}/layout_preview_image.png")
    set_property(TARGET layout_preview APPEND PROPERTY LINK_DEPENDS "${layout_preview_image}")
    target_link_options(layout_preview PRIVATE
        -g0
        -sEXPORTED_FUNCTIONS=_main,_malloc,_free,_preview_set_layout,_preview_set_setting
        -sEXPORTED_RUNTIME_METHODS=HEAPU8
        "SHELL:--preload-file \"${COMMONS_EXAMPLE_FONTS}@/fonts\""
        "SHELL:--preload-file \"${layout_preview_image}@/layout-preview-image.png\"")
endif()

add_executable(
    simple_gui
    simple_gui.cpp
)

target_include_directories(simple_gui PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../common)
target_link_libraries(simple_gui Commons::Gui)

if(COMMONS_FOR_JS)
    set_target_properties(simple_gui PROPERTIES LINK_FLAGS "${CMAKE_EXE_LINKER_FLAGS} --preload-file fonts -s ALLOW_MEMORY_GROWTH=1") #--embed-file ${CMAKE_CURRENT_SOURCE_DIR}/../@fonts/Quicksand-.ttf")
    target_compile_options(simple_gui PRIVATE -pthread)
endif()

if (CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    target_compile_options(test_gui PRIVATE -fbracket-depth=400)
endif()

if(APPLE)
set_target_properties(test_gui PROPERTIES
  MACOSX_BUNDLE TRUE
  MACOSX_BUNDLE_GUI_IDENTIFIER "app.trex.test_gui"
  MACOSX_BUNDLE_BUNDLE_NAME TRex
  MACOSX_BUNDLE_INFO_STRING "Testing some GUI functions"
  MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/Info.plist
)
set_target_properties(simple_gui PROPERTIES
  MACOSX_BUNDLE TRUE
  MACOSX_BUNDLE_GUI_IDENTIFIER "app.trex.simple_gui"
  MACOSX_BUNDLE_BUNDLE_NAME TRex
  MACOSX_BUNDLE_INFO_STRING "Testing some GUI functions"
  MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/Info.plist
)
endif()

if(NOT COMMONS_NO_PYTHON)
    add_executable(
        test_python
        test_python.cpp
    )

    target_include_directories(test_python PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../common)
    target_link_libraries(test_python Commons::All)
    target_link_libraries(test_python pybind11::pybind11 pybind11::embed pybind11::module)

    if(COMMONS_FOR_JS)
        set_target_properties(test_python PROPERTIES LINK_FLAGS "${CMAKE_EXE_LINKER_FLAGS}") #--embed-file ${CMAKE_CURRENT_SOURCE_DIR}/../@fonts/Quicksand-.ttf")
    endif()

    if(NOT COMMONS_ENABLE_MODULES AND NOT COMMONS_DONT_USE_PCH
            AND COMMONS_CAN_REUSE_PCH_ACROSS_TARGETS
            AND DEFINED COMMONS_PCH_OWNER AND NOT "${COMMONS_PCH_OWNER}" STREQUAL "")
        target_precompile_headers(test_python REUSE_FROM ${COMMONS_PCH_OWNER})
    endif()

    install(TARGETS test_python
        EXPORT test_python
        LIBRARY DESTINATION lib
        ARCHIVE DESTINATION lib
        RUNTIME DESTINATION bin
        BUNDLE DESTINATION bin
        INCLUDES DESTINATION include
        CONFIGURATIONS Release
    )
endif()

if(COMMONS_ENABLE_MODULES AND NOT CMAKE_VERSION VERSION_LESS "3.28.0")
    add_executable(
        modules_smoke
        modules_smoke.cpp
    )
    target_link_libraries(modules_smoke PRIVATE Commons::All)
endif()

function(copy_resources EXEC_NAME FILES)
    foreach(comp ${FILES})
        get_filename_component(comp_abs ${comp} ABSOLUTE)  # Get absolute path
        if(EXISTS ${comp_abs})
            get_filename_component(comp_s ${comp_abs} NAME)
            if(IS_DIRECTORY ${comp_abs})
                if(NOT "${CMAKE_SYSTEM_NAME}" MATCHES "Darwin")
                    add_custom_command(TARGET ${EXEC_NAME} POST_BUILD
                        COMMAND ${CMAKE_COMMAND} -E copy_directory
                            "${comp_abs}"
                            "$<TARGET_FILE_DIR:${EXEC_NAME}>/${comp_s}"
                        COMMENT "Copying directory ${comp_abs} to $<TARGET_FILE_DIR:${EXEC_NAME}>/${comp_s}"
                    )
                else()
                    add_custom_command(TARGET ${EXEC_NAME} POST_BUILD
                        COMMAND ${CMAKE_COMMAND} -E copy_directory
                            "${comp_abs}"
                            "$<TARGET_FILE_DIR:${EXEC_NAME}>/../Resources/${comp_s}"
                        COMMENT "Copying directory ${comp_abs} to $<TARGET_FILE_DIR:${EXEC_NAME}>/../Resources/${comp_s}"
                    )
                endif()
            else()
                if(NOT "${CMAKE_SYSTEM_NAME}" MATCHES "Darwin")
                    add_custom_command(TARGET ${EXEC_NAME} POST_BUILD
                        COMMAND ${CMAKE_COMMAND} -E copy
                            "${comp_abs}"
                            "$<TARGET_FILE_DIR:${EXEC_NAME}>/${comp_s}"
                        COMMENT "Copying ${comp_abs} to $<TARGET_FILE_DIR:${EXEC_NAME}>/${comp_s}"
                    )
                else()
                    add_custom_command(TARGET ${EXEC_NAME} POST_BUILD
                        COMMAND ${CMAKE_COMMAND} -E copy
                            "${comp_abs}"
                            "$<TARGET_FILE_DIR:${EXEC_NAME}>/../Resources/${comp_s}"
                        COMMENT "Copying ${comp_abs} to $<TARGET_FILE_DIR:${EXEC_NAME}>/../Resources/${comp_s}"
                    )
                    add_custom_command(TARGET ${EXEC_NAME} POST_BUILD
                        COMMAND ${CMAKE_COMMAND} -E create_symlink
                            "${comp_abs}"
                            "$<TARGET_FILE_DIR:${EXEC_NAME}>/../Resources/${comp_s}"
                        COMMENT "Creating symlink for ${comp_abs} in $<TARGET_FILE_DIR:${EXEC_NAME}>/../Resources/${comp_s}"
                    )
                endif()
            endif()
        else()
            message(WARNING "The file/directory ${comp_abs} does not exist.")
        endif()
    endforeach()
endfunction()

set(RESOURCE_COPY_FILES ${COMMONS_EXAMPLE_FONTS} ${CMAKE_CURRENT_SOURCE_DIR}/test_gui.json)
copy_resources(test_gui "${RESOURCE_COPY_FILES}")
copy_resources(simple_gui "${RESOURCE_COPY_FILES}")
