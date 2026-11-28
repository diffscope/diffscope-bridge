foreach(format IN ITEMS VST3 LV2 AU)
    if(TARGET DiffScopeBridge_${format})
        get_target_property(bundle DiffScopeBridge_${format} JUCE_PLUGIN_ARTEFACT_FILE)
        install(DIRECTORY "${bundle}"
            DESTINATION "${format}"
            USE_SOURCE_PERMISSIONS
            PATTERN "*.ilk" EXCLUDE
            PATTERN "*.pdb" EXCLUDE
        )
    endif()
endforeach()

install(FILES "${PROJECT_SOURCE_DIR}/COPYING" DESTINATION . RENAME COPYING.txt)

if(APPLICATION_CONFIGURE_INSTALLER)
    get_target_property(APPLICATION_DISPLAY_NAME DiffScopeBridge JUCE_PRODUCT_NAME)
    get_target_property(APPLICATION_VENDOR_NAME DiffScopeBridge JUCE_COMPANY_NAME)
    get_target_property(APPLICATION_ID DiffScopeBridge JUCE_BUNDLE_ID)

    if(NOT DEFINED APPLICATION_SEMVER)
        set(APPLICATION_SEMVER "${PROJECT_VERSION}")
    endif()
    if(NOT DEFINED APPLICATION_INSTALLER_OUTPUT_DIR)
        set(APPLICATION_INSTALLER_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}")
    endif()
    if(NOT DEFINED APPLICATION_INSTALLER_FILE_BASE)
        set(APPLICATION_INSTALLER_FILE_BASE "${PROJECT_NAME}_installer")
    endif()

    if(WIN32)
        add_subdirectory(installer/windows)
    elseif(APPLE)
        add_subdirectory(installer/macos)
    endif()
endif()
