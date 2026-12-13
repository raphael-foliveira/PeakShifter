if(NOT APPLE OR NOT XCODE OR NOT EXISTS "${SMTG_AUDIOUNIT_SDK_PATH}/AudioUnitSDK.xcodeproj")
    message(FATAL_ERROR "AU requires macOS, Xcode and SMTG_AUDIOUNIT_SDK_PATH")
endif()
# The SDK sample symlinks a developer VST3. Embed a copy for distribution
# and leave the user's Components directory untouched.
set(wrapper "${VST3_SDK_PATH}/public.sdk/source/vst/auwrapper")
set(au_sdk_lib "${CMAKE_BINARY_DIR}/AppleSDK/Release/libAudioUnitSDK.a")
add_custom_command(OUTPUT "${au_sdk_lib}"
    COMMAND xcodebuild -project "${SMTG_AUDIOUNIT_SDK_PATH}/AudioUnitSDK.xcodeproj"
        -target AudioUnitSDK -configuration Release "SYMROOT=${CMAKE_BINARY_DIR}/AppleSDK"
        "ARCHS=arm64 x86_64" ONLY_ACTIVE_ARCH=NO GCC_TREAT_WARNINGS_AS_ERRORS=NO build
    VERBATIM)
add_custom_target(AppleAUBase DEPENDS "${au_sdk_lib}")
add_library(PeakShifterAU MODULE "${wrapper}/aucocoaview.mm" "${wrapper}/auwrapper.mm"
    "${wrapper}/NSDataIBStream.mm")
add_dependencies(PeakShifterAU AppleAUBase PeakShifter)
target_compile_features(PeakShifterAU PRIVATE cxx_std_17)
target_compile_definitions(PeakShifterAU PRIVATE SMTG_AUWRAPPER_USES_AUSDK CA_USE_AUDIO_PLUGIN_ONLY=0
    SMTG_AUCocoaUIBase_CLASS_NAME=DundasDSP_PeakShifter_AUView)
target_include_directories(PeakShifterAU PRIVATE "${SMTG_AUDIOUNIT_SDK_PATH}/include")
target_link_libraries(PeakShifterAU PRIVATE sdk_hosting "${au_sdk_lib}"
    "-framework AudioUnit" "-framework CoreMIDI" "-framework AudioToolbox"
    "-framework CoreFoundation" "-framework Carbon" "-framework Cocoa" "-framework CoreAudio")
math(EXPR AU_VERSION "(${PROJECT_VERSION_MAJOR} << 16) + (${PROJECT_VERSION_MINOR} << 8) + ${PROJECT_VERSION_PATCH}")
configure_file(formats/AU.plist.in PeakShifterAU.plist @ONLY)
set_target_properties(PeakShifterAU PROPERTIES BUNDLE TRUE BUNDLE_EXTENSION component
    OUTPUT_NAME PeakShifter LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/AU"
    MACOSX_BUNDLE_INFO_PLIST "${CMAKE_BINARY_DIR}/PeakShifterAU.plist"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER com.dundasdsp.peakshifter.au
    XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED NO OBJCXX_STANDARD 17)
get_target_property(vst_package PeakShifter SMTG_PLUGIN_PACKAGE_PATH)
set(au_bundle "${CMAKE_BINARY_DIR}/AU/$<CONFIG>/PeakShifter.component")
add_custom_target(PackageAU
    COMMAND "${CMAKE_COMMAND}" -E copy "${CMAKE_BINARY_DIR}/PeakShifterAU.plist" "${au_bundle}/Contents/Info.plist"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${au_bundle}/Contents/Resources"
    COMMAND "${CMAKE_COMMAND}" -E copy "${SMTG_AUDIOUNIT_SDK_PATH}/LICENSE.txt" "${au_bundle}/Contents/Resources/AudioUnitSDK-LICENSE.txt"
    COMMAND "${CMAKE_COMMAND}" -E rm -rf "${au_bundle}/Contents/Resources/plugin.vst3"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory "${vst_package}" "${au_bundle}/Contents/Resources/plugin.vst3"
    COMMAND codesign --force --sign - "${au_bundle}/Contents/Resources/plugin.vst3"
    COMMAND codesign --force --sign - "${au_bundle}"
    DEPENDS PeakShifterAU VERBATIM)
