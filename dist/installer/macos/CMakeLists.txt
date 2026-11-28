if(CMAKE_OSX_ARCHITECTURES)
    string(REPLACE ";" "," APPLICATION_ARCHITECTURES "${CMAKE_OSX_ARCHITECTURES}")
else()
    set(APPLICATION_ARCHITECTURES "${CMAKE_SYSTEM_PROCESSOR}")
endif()

if(CMAKE_OSX_DEPLOYMENT_TARGET)
    set(APPLICATION_VOLUME_CHECK "<volume-check><allowed-os-versions><os-version min=\"${CMAKE_OSX_DEPLOYMENT_TARGET}\"/></allowed-os-versions></volume-check>")
endif()

set(APPLICATION_BUNDLE_NAME "${APPLICATION_DISPLAY_NAME}.vst3")
configure_file(component.plist.in vst3.plist @ONLY)
set(APPLICATION_BUNDLE_NAME "${APPLICATION_DISPLAY_NAME}.component")
configure_file(component.plist.in au.plist @ONLY)

configure_file(Distribution.xml.in Distribution.xml @ONLY)
configure_file(CreatePackage.cmake.in CreatePackage.cmake @ONLY)
