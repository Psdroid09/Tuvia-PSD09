set(VITUBE_PAF_ROOT "${CMAKE_SOURCE_DIR}/build/paf" CACHE PATH "Local PAF headers/stubs")
if(NOT EXISTS "${VITUBE_PAF_ROOT}/include/paf.h")
  message(FATAL_ERROR "Run python tools/bootstrap_paf.py --sdk <VitaSDK> first")
endif()
find_library(VITUBE_PAF_LIBRARY ScePaf_stub_weak
  PATHS "${VITUBE_PAF_ROOT}/lib" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)
add_library(vitube_paf INTERFACE)
target_include_directories(vitube_paf SYSTEM INTERFACE "${VITUBE_PAF_ROOT}/include")
target_compile_options(vitube_paf INTERFACE
  $<$<COMPILE_LANGUAGE:CXX>:-fshort-wchar;-fno-short-enums;-fno-rtti;-fno-exceptions;-fno-builtin;-fno-sized-deallocation>)
target_compile_options(vitube_paf INTERFACE "$<$<COMPILE_LANGUAGE:CXX>:-D__declspec(x)=>")
target_link_libraries(vitube_paf INTERFACE "${VITUBE_PAF_LIBRARY}")

set(VITUBE_CXML_TOOL "" CACHE FILEPATH "psp2cxml-tool executable")
if(NOT VITUBE_CXML_TOOL)
  find_program(VITUBE_CXML_TOOL_FOUND NAMES psp2cxml-tool psp2cxml-tool.exe
    HINTS "${CMAKE_SOURCE_DIR}/build/host-tools")
  set(VITUBE_CXML_TOOL "${VITUBE_CXML_TOOL_FOUND}")
endif()
if(NOT EXISTS "${VITUBE_CXML_TOOL}")
  message(FATAL_ERROR "Set VITUBE_CXML_TOOL to the psp2cxml-tool executable")
endif()
set(VITUBE_PAF_RESOURCE "${CMAKE_CURRENT_BINARY_DIR}/vitube.rco")
find_package(Python3 REQUIRED COMPONENTS Interpreter)
file(GLOB VITUBE_PAF_TEXTURES CONFIGURE_DEPENDS
  "${CMAKE_SOURCE_DIR}/resource/texture/*.png"
  "${CMAKE_SOURCE_DIR}/resource/texture/*.gim")
# UI text, one BHBB-style string set per language; the RCO's <stringtable>
# compiles them (see tools/strings_xml.py).
file(GLOB VITUBE_PAF_LOCALES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/resource/locale/*.xml")
add_custom_command(OUTPUT "${VITUBE_PAF_RESOURCE}"
  COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/resource"
  COMMAND "${CMAKE_COMMAND}" -E copy_if_different
    "${CMAKE_SOURCE_DIR}/resource/vitube.xml" "${CMAKE_CURRENT_BINARY_DIR}/resource/vitube.xml"
  COMMAND "${CMAKE_COMMAND}" -E copy_directory
    "${CMAKE_SOURCE_DIR}/resource/texture" "${CMAKE_CURRENT_BINARY_DIR}/resource/texture"
  COMMAND "${CMAKE_COMMAND}" -E copy_directory
    "${CMAKE_SOURCE_DIR}/resource/locale" "${CMAKE_CURRENT_BINARY_DIR}/resource/locale"
  COMMAND "${CMAKE_COMMAND}" -E rm -f "${CMAKE_CURRENT_BINARY_DIR}/resource/vitube.rco"
  COMMAND "${VITUBE_CXML_TOOL}" "${CMAKE_CURRENT_BINARY_DIR}/resource/vitube.xml"
  # psp2cxml-tool writes UTF-8 byte counts as wstring lengths; PAF then
  # rejects every non-ASCII string (all of the Chinese text).
  COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_SOURCE_DIR}/tools/fix_cxml_wstrings.py"
    "${CMAKE_CURRENT_BINARY_DIR}/resource/vitube.rco"
  COMMAND "${CMAKE_COMMAND}" -E copy
    "${CMAKE_CURRENT_BINARY_DIR}/resource/vitube.rco" "${VITUBE_PAF_RESOURCE}"
  DEPENDS "${CMAKE_SOURCE_DIR}/resource/vitube.xml" ${VITUBE_PAF_TEXTURES} ${VITUBE_PAF_LOCALES}
    "${CMAKE_SOURCE_DIR}/tools/fix_cxml_wstrings.py" VERBATIM)
add_custom_target(vitube_resources DEPENDS "${VITUBE_PAF_RESOURCE}")
