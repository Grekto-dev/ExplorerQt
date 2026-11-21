# SPDX-License-Identifier: GPL-2.0-or-later
# Generates the win11-clean / win11-clean-dark icon themes at configure time (deterministic, offline) with
# tools/icons/build_clean_theme.py and returns the generated files. Only used when -DEXPLORER_ICON_THEME=clean
# (and by the tests, against tests/icons/fixtures/clean). Re-runs when the mapping, palette, provenance, SVGs or
# the tools change.  Optional third argument: the icons/clean-like source root.
function(explorer_generate_clean_theme OUT_DIR OUT_FILES)
    if(NOT Python3_EXECUTABLE)
        find_package(Python3 COMPONENTS Interpreter REQUIRED)
    endif()
    set(_here "${CMAKE_CURRENT_FUNCTION_LIST_DIR}")
    if(ARGC GREATER 2)
        set(_root "${ARGV2}")
    else()
        set(_root "${_here}")
    endif()
    file(GLOB _svgs CONFIGURE_DEPENDS "${_root}/svg/*.svg")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${_root}/mapping.json" "${_root}/palette.json" "${_root}/provenance.json"
        "${_here}/../../tools/icons/build_clean_theme.py" "${_here}/../../tools/icons/cleanroom_check.py" ${_svgs})
    execute_process(COMMAND "${Python3_EXECUTABLE}" "${_here}/../../tools/icons/build_clean_theme.py"
        --root "${_root}" --out "${OUT_DIR}"
        RESULT_VARIABLE _rc OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
    if(NOT _rc EQUAL 0)
        message(FATAL_ERROR "build_clean_theme.py failed: ${_out}${_err}")
    endif()
    file(GLOB_RECURSE _files "${OUT_DIR}/*")
    list(SORT _files)
    set(${OUT_FILES} ${_files} PARENT_SCOPE)
endfunction()
