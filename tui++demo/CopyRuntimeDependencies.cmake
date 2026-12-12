# Copies the executable's non-system runtime dependencies next to it.
#
# The FFmpeg DLLs import their codec and support DLLs by name, and Windows
# resolves the whole import tree before main() runs: an exe started from
# Explorer fails with "libz-1.dll not found" unless every one of those DLLs is
# in the executable's directory or on PATH. This script collects the closure
# from the directories that supplied the DLLs (the toolchain's bin and the
# directory of the zlib compatibility name, when one was found) and copies it
# beside the exe; Windows system DLLs are left to the system.
if(POLICY CMP0207)
  cmake_policy(SET CMP0207 NEW)
endif()

if(NOT EXISTS "${EXECUTABLE}")
  return()
endif()

set(search_dirs "")
foreach(directory IN LISTS SEARCH_DIRS)
  if(IS_DIRECTORY "${directory}")
    get_filename_component(directory "${directory}" ABSOLUTE)
    string(REPLACE "\\" "/" directory "${directory}")
    list(APPEND search_dirs "${directory}")
  endif()
endforeach()
if(NOT search_dirs)
  return()
endif()

file(GET_RUNTIME_DEPENDENCIES
    EXECUTABLES "${EXECUTABLE}"
    DIRECTORIES ${search_dirs}
    RESOLVED_DEPENDENCIES_VAR dependencies
    UNRESOLVED_DEPENDENCIES_VAR unresolved)

foreach(dependency IN LISTS dependencies)
  get_filename_component(dependency_dir "${dependency}" DIRECTORY)
  string(REPLACE "\\" "/" dependency_dir "${dependency_dir}")
  list(FIND search_dirs "${dependency_dir}" index)
  if(index GREATER_EQUAL 0)
    get_filename_component(dependency_name "${dependency}" NAME)
    file(COPY_FILE "${dependency}" "${DESTINATION}/${dependency_name}" ONLY_IF_DIFFERENT)
  endif()
endforeach()
