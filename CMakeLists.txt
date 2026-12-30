# OpenGrip. One host is built at a time. tools/get-libraries.sh copies the pinned library first.
cmake_minimum_required(VERSION 3.24)
project(OpenGrip VERSION 0.1.0 DESCRIPTION "The common plug-in API of the Grip family" LANGUAGES C CXX)
if(APPLE)
  enable_language(OBJCXX)
endif()

set(OPENGRIP_HOST "OFX" CACHE STRING "The host library to build for: OFX")
option(OPENGRIP_BUILD_TESTS "Build the tests" ${PROJECT_IS_TOP_LEVEL})
option(OPENGRIP_BUILD_MINIHOST "Build the host library's mini host" ${OPENGRIP_BUILD_TESTS})
set_property(CACHE OPENGRIP_HOST PROPERTY STRINGS OFX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)
if(APPLE AND NOT CMAKE_OSX_DEPLOYMENT_TARGET)
  set(CMAKE_OSX_DEPLOYMENT_TARGET "13.5" CACHE STRING "The oldest macOS" FORCE)
endif()

# The folder of a pinned library, from libraries.txt.
function(opengrip_library name out)
  file(STRINGS "${PROJECT_SOURCE_DIR}/libraries.txt" line REGEX "^${name} ")
  string(REPLACE " " "-" folder "${line}")
  set(path "${PROJECT_SOURCE_DIR}/build/libraries/${folder}")
  if(NOT EXISTS "${path}/.complete")
    message(FATAL_ERROR "${path} is missing. Run tools/get-libraries.sh.")
  endif()
  set(${out} "${path}" PARENT_SCOPE)
endfunction()

if(NOT OPENGRIP_HOST STREQUAL "OFX")
  message(FATAL_ERROR "OPENGRIP_HOST is ${OPENGRIP_HOST}. Only OFX is built so far.")
endif()
opengrip_library(OfxGrip OFXGRIP_DIR)
set(OFXGRIP_BUILD_TESTS OFF)
set(OFXGRIP_BUILD_PLUGINS OFF)
set(OFXGRIP_BUILD_MINIHOST ${OPENGRIP_BUILD_MINIHOST})
# GCC reports faults in the library that are none when it optimizes. Only OpenGrip's own warnings are errors.
set(OFXGRIP_WARNINGS_AS_ERRORS OFF)
add_subdirectory("${OFXGRIP_DIR}" OfxGrip EXCLUDE_FROM_ALL)

if(MSVC)
  set(OPENGRIP_WARNINGS /W4)
else()
  set(OPENGRIP_WARNINGS -Wall -Wextra -Wpedantic -Wshadow -Wconversion)
endif()
if(PROJECT_IS_TOP_LEVEL)
  list(APPEND OPENGRIP_WARNINGS $<IF:$<CXX_COMPILER_ID:MSVC>,/WX,-Werror>)
endif()

add_library(opengrip STATIC src/hooks.cpp src/image.cpp src/memory.cpp src/model.cpp src/parameters.cpp src/saved.cpp src/values.cpp)
add_library(OpenGrip::opengrip ALIAS opengrip)
set_target_properties(opengrip PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(opengrip PUBLIC include)
target_compile_definitions(opengrip PUBLIC OPENGRIP_HOST_OFX)
target_link_libraries(opengrip PUBLIC OfxGrip::ofxgrip)
target_compile_options(opengrip PRIVATE ${OPENGRIP_WARNINGS})

# A host in memory that checks an effect's hooks.
add_library(opengrip_nullhost STATIC EXCLUDE_FROM_ALL nullhost/src/NullHost.cpp)
add_library(OpenGrip::nullhost ALIAS opengrip_nullhost)
target_include_directories(opengrip_nullhost PUBLIC nullhost/include)
target_link_libraries(opengrip_nullhost PUBLIC opengrip)
target_compile_options(opengrip_nullhost PRIVATE ${OPENGRIP_WARNINGS})

# The adapter of the host. Its entry points are compiled into each product.
add_library(opengrip_ofx STATIC EXCLUDE_FROM_ALL adapters/ofx/src/AppliedEffect.cpp adapters/ofx/src/ControlWindows.cpp adapters/ofx/src/Conversions.cpp adapters/ofx/src/Device.cpp adapters/ofx/src/LiveEffects.cpp adapters/ofx/src/OverlayParts.cpp adapters/ofx/src/Plugin.cpp adapters/ofx/src/Values.cpp)
set_target_properties(opengrip_ofx PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(opengrip_ofx PUBLIC opengrip)
target_compile_options(opengrip_ofx PRIVATE ${OPENGRIP_WARNINGS})
include(cmake/OpenGripProduct.cmake)

if(OPENGRIP_BUILD_TESTS)
  enable_testing()
  foreach(name values parameters hooks)
    add_executable(test_${name} tests/${name}.cpp)
    target_link_libraries(test_${name} PRIVATE opengrip_nullhost)
    add_test(NAME ${name} COMMAND test_${name})
  endforeach()

  # The adapter in OfxGrip's mini host. The older release of a fixture gives a project to open.
  set(fixtures tests/ofx/Changes.cpp tests/ofx/Controls.cpp tests/ofx/Light.cpp tests/ofx/Operations.cpp tests/ofx/Placed.cpp tests/ofx/Ramp.cpp)
  opengrip_add_product(Fixtures IDENTIFIER org.opengrip.fixtures EFFECTS ${fixtures}
    KERNELS "${OFXGRIP_DIR}/plugins/Spot/Spot.slang" "${OFXGRIP_DIR}/tests/fixtures/kernels/GripBlur.slang" "${OFXGRIP_DIR}/tests/fixtures/kernels/GripTrail.slang")
  # For a look at a real host. It shows the part that a host asks for, so its parts differ from the whole.
  opengrip_add_product(OpenGripMoments IDENTIFIER org.opengrip.live EFFECTS tests/ofx/Moments.cpp tests/ofx/Controls.cpp tests/ofx/Ramp.cpp)
  opengrip_add_product(OlderFixtures IDENTIFIER org.opengrip.older EFFECTS tests/ofx/Changes.cpp)
  target_compile_definitions(ofxgrip_plugin_OlderFixtures PRIVATE OPENGRIP_TEST_OLDER)
  add_executable(test_adapter tests/ofx/adapter.cpp)
  target_link_libraries(test_adapter PRIVATE OfxGrip::minihost)
  add_dependencies(test_adapter ofxgrip_plugin_Fixtures ofxgrip_plugin_OlderFixtures)
  add_test(NAME adapter COMMAND test_adapter "${CMAKE_CURRENT_BINARY_DIR}/Fixtures.ofx.bundle" "${CMAKE_CURRENT_BINARY_DIR}/OlderFixtures.ofx.bundle")
  # The windows. The adapter is linked in, because the test holds the views that a platform would.
  add_executable(test_windows tests/ofx/windows.cpp tests/ofx/Controls.cpp adapters/ofx/src/Entry.cpp)
  target_include_directories(test_windows PRIVATE adapters/ofx/src)
  target_compile_definitions(test_windows PRIVATE "OPENGRIP_PRODUCT=\"org.opengrip.windows\"")
  target_link_libraries(test_windows PRIVATE opengrip_ofx OfxGrip::minihost)
  add_test(NAME windows COMMAND test_windows)
  # Their rules in the null host.
  add_dependencies(test_hooks check_Fixtures)
  add_test(NAME fixtures COMMAND check_Fixtures)
endif()
