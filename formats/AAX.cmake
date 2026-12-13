if(NOT TARGET aax_wrapper)
    message(FATAL_ERROR "Set SMTG_AAX_SDK_PATH to the AAX SDK root before configuring")
endif()
add_library(PeakShifterAAX MODULE Plugin.cpp ${peakshifter_editor} formats/AAX.cpp)
target_compile_features(PeakShifterAAX PRIVATE cxx_std_17)
target_link_libraries(PeakShifterAAX PRIVATE "$<LINK_LIBRARY:WHOLE_ARCHIVE,aax_wrapper>" sdk)
math(EXPR version_number "(${PROJECT_VERSION_MAJOR} << 16) + (${PROJECT_VERSION_MINOR} << 8) + ${PROJECT_VERSION_PATCH}")
target_compile_definitions(PeakShifterAAX PRIVATE PEAKSHIFTER_VERSION=${version_number})
set_target_properties(PeakShifterAAX PROPERTIES OUTPUT_NAME PeakShifter PREFIX "")
if(APPLE)
    target_sources(PeakShifterAAX PRIVATE "${public_sdk_SOURCE_DIR}/source/main/macmain.cpp")
    target_link_libraries(PeakShifterAAX PRIVATE ${APPKIT_FRAMEWORK} "-framework CoreFoundation")
    set_target_properties(PeakShifterAAX PROPERTIES BUNDLE TRUE BUNDLE_EXTENSION aaxplugin
        MACOSX_BUNDLE_GUI_IDENTIFIER com.dundasdsp.peakshifter.aax
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER com.dundasdsp.peakshifter.aax
        OBJCXX_STANDARD 17 LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/AAX")
else()
    target_sources(PeakShifterAAX PRIVATE "${public_sdk_SOURCE_DIR}/source/main/dllmain.cpp")
    target_link_libraries(PeakShifterAAX PRIVATE gdiplus)
    target_compile_definitions(PeakShifterAAX PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)
    target_compile_options(PeakShifterAAX PRIVATE /utf-8)
    set_target_properties(PeakShifterAAX PROPERTIES SUFFIX ".aaxplugin"
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/AAX/$<CONFIG>/PeakShifter.aaxplugin/Contents/x64")
endif()
