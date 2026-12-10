juce_add_plugin(DiffScopeBridge
    COMPANY_NAME "OpenVPI"
    PRODUCT_NAME "DiffScope Bridge"
    BUNDLE_ID org.diffscope.bridge
    PLUGIN_MANUFACTURER_CODE Ovpi
    PLUGIN_CODE DsBr
    LV2URI "https://github.com/diffscope/diffscope-bridge"
    IS_SYNTH TRUE
    FORMATS VST3 AU LV2 Standalone
)

juce_add_binary_data(DiffScopeBridgeBinaryData
    NAMESPACE BinaryData
    SOURCES resources/BannerLight.png
)

target_sources(DiffScopeBridge PRIVATE
    AudioPort.cpp AudioPort.h
    BridgeButton.cpp BridgeButton.h
    BridgeClient.cpp BridgeClient.h
    ControlCodec.h ControlStream.h
    EditorLookAndFeel.cpp EditorLookAndFeel.h
    EditorStyle.cpp EditorStyle.h
    PluginEditor.cpp PluginEditor.h
    PluginProcessor.cpp PluginProcessor.h
    WindowActivation.h
)

set_property(SOURCE PluginEditor.cpp APPEND PROPERTY COMPILE_DEFINITIONS
    "DIFFSCOPE_BRIDGE_SEMVER=\"${APPLICATION_SEMVER}\""
)

if(WIN32)
    target_sources(DiffScopeBridge PRIVATE ControlStream_win.cpp WindowActivation_win.cpp)
    target_compile_definitions(DiffScopeBridge PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_link_libraries(DiffScopeBridge PRIVATE user32)
else()
    target_sources(DiffScopeBridge PRIVATE ControlStream_unix.cpp)
    if(APPLE)
        find_library(DIFFSCOPE_BRIDGE_APPKIT AppKit REQUIRED)
        target_sources(DiffScopeBridge PRIVATE WindowActivation_mac.mm)
        target_link_libraries(DiffScopeBridge PRIVATE "${DIFFSCOPE_BRIDGE_APPKIT}")
        set_target_properties(DiffScopeBridge PROPERTIES OBJCXX_STANDARD 20 OBJCXX_STANDARD_REQUIRED YES)
    endif()
endif()

target_include_directories(DiffScopeBridge PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(DiffScopeBridge PRIVATE cxx_std_20)
target_compile_options(DiffScopeBridge PRIVATE "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/Zc:__cplusplus>")
target_compile_definitions(DiffScopeBridge PUBLIC
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_USE_CURL=0
    JUCE_WEB_BROWSER=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)
target_link_libraries(DiffScopeBridge PRIVATE
    Boost::asio
    DiffScopeBridgeBinaryData
    DiffScopeBridgeProtocol::DiffScopeBridgeProtocol
    iceoryx2-cxx::static-lib-cxx
    juce::juce_audio_utils
)
