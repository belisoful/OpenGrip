# opengrip_add_product: one bundle of effects for the host of the build.
#
#   opengrip_add_product(<Name> IDENTIFIER <reverse DNS> EFFECTS <effect>.cpp ... [KERNELS <kernel>.slang ...]
#                        [HOSTS <host> ...] [ADOBE_PREFIX <text>] [LIBRARIES <target> ...] [RESOURCES <file> ...])
#
# The target check_<Name> runs every effect through the null host's rules.
#
# HOSTS limits the product to some hosts, as OFX. A build for another host skips it. A kernel's entry function has the
# kernel's name in the metadata of its source, and the emitted files stand beside the source.
function(opengrip_add_product name)
  cmake_parse_arguments(PARSE_ARGV 1 OGP "" "IDENTIFIER;ADOBE_PREFIX" "EFFECTS;KERNELS;HOSTS;LIBRARIES;RESOURCES")
  if(NOT OGP_IDENTIFIER OR NOT OGP_EFFECTS)
    message(FATAL_ERROR "opengrip_add_product(${name}) needs IDENTIFIER and EFFECTS")
  endif()
  if(OGP_UNPARSED_ARGUMENTS)
    message(FATAL_ERROR "opengrip_add_product(${name}) does not know ${OGP_UNPARSED_ARGUMENTS}")
  endif()
  if(OGP_HOSTS AND NOT OPENGRIP_HOST IN_LIST OGP_HOSTS)
    return()
  endif()
  set(adapter "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../adapters/ofx/src")
  ofxgrip_add_plugin(NAME ${name} IDENTIFIER ${OGP_IDENTIFIER} SOURCES ${OGP_EFFECTS} "${adapter}/Entry.cpp" LIBRARIES opengrip_ofx ${OGP_LIBRARIES} RESOURCES ${OGP_RESOURCES})
  set(target ofxgrip_plugin_${name})
  target_include_directories(${target} PRIVATE "${adapter}")
  target_compile_definitions(${target} PRIVATE "OPENGRIP_PRODUCT=\"${OGP_IDENTIFIER}\"")
  add_executable(check_${name} EXCLUDE_FROM_ALL ${OGP_EFFECTS} "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/check.cpp")
  target_link_libraries(check_${name} PRIVATE opengrip_nullhost ${OGP_LIBRARIES})
  foreach(kernel IN LISTS OGP_KERNELS)
    get_filename_component(path "${kernel}" ABSOLUTE)
    string(REGEX REPLACE "\\.slang$" ".metal.json" reflection "${path}")
    set(entry "")
    if(EXISTS "${reflection}")
      file(READ "${reflection}" json)
      string(JSON entry ERROR_VARIABLE missing GET "${json}" entryPoints 0 name)
    endif()
    if(NOT entry)
      message(FATAL_ERROR "${reflection} is missing or names no entry point")
    endif()
    ofxgrip_add_kernels(TARGET ${target} KERNELS "${path}" ENTRY ${entry})
    ofxgrip_add_kernels(TARGET check_${name} KERNELS "${path}" ENTRY ${entry})
  endforeach()
endfunction()
