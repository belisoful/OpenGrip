# The three builds of the trial. Trial/build.sh passes the options.
cmake_minimum_required(VERSION 3.24)
project(OpenGripTrial VERSION 0.0.1 LANGUAGES C CXX)
enable_language(OBJCXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(TRIAL_HOST "OFX" CACHE STRING "OFX, AE or FXPLUG")
set(LIBS "${CMAKE_CURRENT_SOURCE_DIR}/../build/libraries")
set(EFFECTS Vignette Wipe CircleUI BrightnessAnalysis Title Later)
# The kernels stay where the examples keep them, so nothing is copied.
set(Vignette_KERNEL "${LIBS}/AEGrip-Examples/OfxGrip/Vignette/VignetteKernel.slang")
set(Vignette_ENTRY vignette)
set(BrightnessAnalysis_KERNEL "${LIBS}/AEGrip-Examples/FxGrip/FxBrightnessAnalysis/EqualizeKernel.slang")
set(BrightnessAnalysis_ENTRY equalize)

if(TRIAL_HOST STREQUAL "OFX")
  set(OFXGRIP_BUILD_TESTS OFF)
  set(OFXGRIP_BUILD_PLUGINS OFF)
  set(OFXGRIP_BUILD_MINIHOST ON)
  add_subdirectory("${LIBS}/OfxGrip" OfxGrip EXCLUDE_FROM_ALL)
  foreach(name IN LISTS EFFECTS)
    string(TOLOWER "${name}" lower)
    ofxgrip_add_plugin(NAME OG${name} IDENTIFIER org.belisoful.opengrip.trial.${lower} SOURCES effects/${name}.cpp)
    target_include_directories(ofxgrip_plugin_OG${name} PRIVATE include)
    target_compile_definitions(ofxgrip_plugin_OG${name} PRIVATE OPENGRIP_TRIAL_OFX)
    if(${name}_KERNEL)
      ofxgrip_add_kernels(TARGET ofxgrip_plugin_OG${name} KERNELS ${${name}_KERNEL} ENTRY ${${name}_ENTRY})
    endif()
  endforeach()
  # original(<name> <source> [<kernel> <entry>]): the example as its own repository builds it.
  set(EX "${LIBS}/OfxGrip-Examples")
  function(original name source)
    string(TOLOWER "${name}" lower)
    ofxgrip_add_plugin(NAME ${name} IDENTIFIER com.belisoful.ofxgrip.examples.${lower} SOURCES "${EX}/${source}")
    cmake_path(GET source PARENT_PATH folder)
    target_include_directories(ofxgrip_plugin_${name} PRIVATE "${EX}/Common" "${EX}/${folder}/..")
    if(ARGC GREATER 2)
      ofxgrip_add_kernels(TARGET ofxgrip_plugin_${name} KERNELS "${EX}/${ARGV2}" ENTRY ${ARGV3})
    endif()
  endfunction()
  original(Vignette Native/Vignette/Vignette.cpp Native/Vignette/VignetteKernel.slang vignette)
  original(Wipe Native/Wipe/Wipe.cpp)
  original(FxBrightnessAnalysis FxGrip/FxBrightnessAnalysis/Native/FxBrightnessAnalysis.cpp FxGrip/FxBrightnessAnalysis/EqualizeKernel.slang equalize)
  original(Title Features/Title/Title.cpp)
  add_executable(trial_ofx runners/ofx.cpp)
  target_link_libraries(trial_ofx PRIVATE OfxGrip::minihost nlohmann_json::nlohmann_json)
elseif(TRIAL_HOST STREQUAL "FXPLUG")
  # Trial/build-fxgrip.sh has built the libraries. The program holds every effect and FxGrip's test host.
  include(FetchContent)
  FetchContent_Declare(nlohmann_json URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
    URL_HASH SHA256=42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa)
  FetchContent_MakeAvailable(nlohmann_json)
  set(FX "${LIBS}/FxGrip")
  set(ADAPTER "${FX}/FxGripAEAdapter")
  set(BUILT "${CMAKE_CURRENT_SOURCE_DIR}/../build/fxgrip/Debug")
  set(SDK "/Library/Developer/SDKs/FxPlug.sdk/Library/Frameworks")
  execute_process(COMMAND xcode-select -p OUTPUT_VARIABLE XCODE OUTPUT_STRIP_TRAILING_WHITESPACE)
  set(XCTEST "${XCODE}/Platforms/MacOSX.platform/Developer")
  add_library(effects OBJECT hosts/fxplug.mm)
  foreach(name IN LISTS EFFECTS)
    target_sources(effects PRIVATE effects/${name}.cpp)
    if(${name}_KERNEL)
      cmake_path(REMOVE_EXTENSION ${name}_KERNEL OUTPUT_VARIABLE kernel)
      add_custom_command(OUTPUT ${name}Kernel.cpp
        COMMAND python3 "${ADAPTER}/bridge/tools/embed-kernel.py" "${kernel}" ${${name}_ENTRY} "${CMAKE_CURRENT_BINARY_DIR}/${name}Kernel.cpp"
        DEPENDS "${${name}_KERNEL}" VERBATIM)
      target_sources(effects PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/${name}Kernel.cpp")
    endif()
  endforeach()
  target_include_directories(effects PUBLIC include "${ADAPTER}/bridge/src" "${ADAPTER}/bridge/include" "${ADAPTER}/include" "${ADAPTER}/external/metal-cpp" "${ADAPTER}/external/slang-prelude")
  target_compile_options(effects PUBLIC -ffp-contract=off "-F${BUILT}" "-F${SDK}" "-F${FX}/Frameworks" $<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>)
  target_link_options(effects PUBLIC "-F${BUILT}" "-F${SDK}" "-F${FX}/Frameworks" -ObjC)
  target_link_libraries(effects PUBLIC "${BUILT}/libFxGripAEAdapter.a" "-framework FxGrip" "-weak_framework FxPlug" "-framework BEFoundation"
    "-framework AppKit" "-framework AVFoundation" "-framework CoreMedia" "-framework Metal" "-framework QuartzCore" "-framework CoreText")

  add_executable(trial_fxplug runners/fxplug.mm "${FX}/FxGripAEAdapterTests/Support/AETestHost.mm")
  target_include_directories(trial_fxplug PRIVATE "${FX}/FxGripAEAdapterTests" "${FX}/FxPlugStub")
  target_compile_options(trial_fxplug PRIVATE "-F${XCTEST}/Library/Frameworks")
  target_link_options(trial_fxplug PRIVATE "-F${XCTEST}/Library/Frameworks"
    "-Wl,-rpath,${BUILT}/FxPlugStub" "-Wl,-rpath,${BUILT}" "-Wl,-rpath,${FX}/Frameworks" "-Wl,-rpath,${XCTEST}/Library/Frameworks" "-Wl,-rpath,${XCTEST}/usr/lib")
  target_link_libraries(trial_fxplug PRIVATE effects nlohmann_json::nlohmann_json "-framework XCTest")

  # The app with the plug-in in it, as Final Cut Pro and Motion load it. Not part of the usual build: a registered copy
  # would show the trial's effects in both hosts.
  set(APP "${CMAKE_CURRENT_BINARY_DIR}/OpenGrip Trial.app/Contents")
  set(PLUGIN "${APP}/PlugIns/OpenGripTrial.pluginkit/Contents")
  configure_file(app/PlugIn-Info.plist.in "${CMAKE_CURRENT_BINARY_DIR}/PlugIn-Info.plist")
  add_executable(trial_plugin EXCLUDE_FROM_ALL app/plugin.mm)
  target_link_libraries(trial_plugin PRIVATE effects)
  target_link_options(trial_plugin PRIVATE "-Wl,-rpath,@loader_path/../Frameworks")
  add_executable(trial_appmain EXCLUDE_FROM_ALL app/app.mm)
  target_compile_options(trial_appmain PRIVATE -fobjc-arc)
  target_link_libraries(trial_appmain PRIVATE "-framework AppKit")
  set(SIGN codesign --force --sign - --timestamp=none)
  set(SANDBOX --entitlements "${CMAKE_CURRENT_SOURCE_DIR}/app/Sandbox.entitlements")
  add_custom_target(trial_app
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${PLUGIN}/MacOS" "${PLUGIN}/Frameworks" "${APP}/MacOS"
    COMMAND "${CMAKE_COMMAND}" -E copy "${CMAKE_CURRENT_BINARY_DIR}/PlugIn-Info.plist" "${PLUGIN}/Info.plist"
    COMMAND "${CMAKE_COMMAND}" -E copy $<TARGET_FILE:trial_plugin> "${PLUGIN}/MacOS/OpenGripTrial"
    COMMAND "${CMAKE_COMMAND}" -E copy $<TARGET_FILE:trial_appmain> "${APP}/MacOS/OpenGrip Trial"
    COMMAND plutil -create xml1 "${APP}/Info.plist"
    COMMAND plutil -insert CFBundleExecutable -string "OpenGrip Trial" "${APP}/Info.plist"
    COMMAND plutil -insert CFBundleIdentifier -string org.belisoful.opengrip.trial.app "${APP}/Info.plist"
    COMMAND plutil -insert CFBundlePackageType -string APPL "${APP}/Info.plist"
    COMMAND plutil -insert CFBundleVersion -string 1 "${APP}/Info.plist"
    COMMAND ditto "${BUILT}/FxGrip.framework" "${PLUGIN}/Frameworks/FxGrip.framework"
    # build-fxgrip.sh turns signing off, so FxGrip's copy lost its headers and was not signed again. The plug-in has its own.
    COMMAND "${CMAKE_COMMAND}" -E rm -rf "${PLUGIN}/Frameworks/FxGrip.framework/Versions/A/Frameworks" "${PLUGIN}/Frameworks/FxGrip.framework/Frameworks"
    COMMAND ditto "${FX}/Frameworks/BEFoundation.framework" "${PLUGIN}/Frameworks/BEFoundation.framework"
    COMMAND ditto /Library/Developer/Frameworks/FxPlug.framework "${PLUGIN}/Frameworks/FxPlug.framework"
    COMMAND ditto /Library/Developer/Frameworks/PluginManager.framework "${PLUGIN}/Frameworks/PluginManager.framework"
    COMMAND ${SIGN} "${PLUGIN}/Frameworks/FxGrip.framework" "${PLUGIN}/Frameworks/BEFoundation.framework" "${PLUGIN}/Frameworks/FxPlug.framework" "${PLUGIN}/Frameworks/PluginManager.framework"
    COMMAND ${SIGN} ${SANDBOX} "${APP}/PlugIns/OpenGripTrial.pluginkit"
    COMMAND ${SIGN} ${SANDBOX} "${CMAKE_CURRENT_BINARY_DIR}/OpenGrip Trial.app"
    DEPENDS trial_plugin trial_appmain VERBATIM)
else()
  set(CMAKE_CXX_VISIBILITY_PRESET hidden)
  set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)
  set(AEGRIP_BUILD_TESTS OFF)
  set(AEGRIP_BUILD_PLUGINS OFF)
  set(AEGRIP_BUILD_PROBES OFF)
  set(AEGRIP_BUILD_MINIHOST ON)
  add_subdirectory("${LIBS}/AEGrip" AEGrip EXCLUDE_FROM_ALL)
  list(APPEND CMAKE_MODULE_PATH "${LIBS}/AEGrip/cmake")
  include(AEGripKernels)
  include(AEGripPlugin)
  function(plugin name source)
    cmake_parse_arguments(P "" "KERNEL;ENTRY" "" ${ARGN})
    string(TOLOWER "${name}" lower)
    aegrip_add_plugin(NAME ${name} BUNDLE_ID org.belisoful.opengrip.trial.${lower} COPYRIGHT "Copyright © 2026 Belisoful"
      SOURCES "${source}" KERNELS ${P_KERNEL} KERNEL_ENTRY "${P_ENTRY}" LIBRARIES AEGrip::features AEGrip::options)
    target_include_directories(${name}_effect PRIVATE include "${LIBS}/AEGrip-Examples/Common")
  endfunction()
  foreach(name IN LISTS EFFECTS)
    plugin(OG${name} "${CMAKE_CURRENT_SOURCE_DIR}/effects/${name}.cpp" KERNEL ${${name}_KERNEL} ENTRY ${${name}_ENTRY})
  endforeach()
  plugin(AdobeCircleUI "${LIBS}/AEGrip-Examples/Adobe/CircleUI/CircleUIEffect.cpp")
  add_executable(trial_ae runners/ae.cpp)
  target_link_libraries(trial_ae PRIVATE AEGrip::minihost nlohmann_json::nlohmann_json)
endif()
