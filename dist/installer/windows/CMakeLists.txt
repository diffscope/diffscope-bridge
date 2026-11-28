string(REPLACE "/" "\\" CMAKE_INSTALL_PREFIX_WIN "${CMAKE_INSTALL_PREFIX}")
string(REPLACE "/" "\\" APPLICATION_INSTALLER_OUTPUT_DIR_WIN "${APPLICATION_INSTALLER_OUTPUT_DIR}")

if(INNOSETUP_USE_UNOFFICIAL_LANGUAGE)
    set(INNOSETUP_SETUP_UNOFFICIAL_LANGUAGES "#include \"setup-unofficial-languages.iss\"")
    set(INNOSETUP_INCLUDE_UNOFFICIAL_LANGUAGES 1)
    configure_file(setup-unofficial-languages.iss.in setup-unofficial-languages.iss @ONLY)
else()
    set(INNOSETUP_INCLUDE_UNOFFICIAL_LANGUAGES 0)
endif()

configure_file(setup.iss.in setup.iss @ONLY)
