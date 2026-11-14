# SPDX-License-Identifier: GPL-2.0-or-later
# Generates the win11-fluent / win11-fluent-dark icon themes at configure time (deterministic, offline) and
# returns the generated files. Re-runs when the mapping, palette, manifest, SVGs or the builder change.
function(explorer_generate_fluent_theme OUT_DIR OUT_FILES)
    if(NOT Python3_EXECUTABLE)
        find_package(Python3 COMPONENTS Interpreter REQUIRED)
    endif()
    set(_root "${CMAKE_CURRENT_FUNCTION_LIST_DIR}")
    file(GLOB _svgs CONFIGURE_DEPENDS "${_root}/svg/*.svg")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${_root}/mapping.json" "${_root}/palette.json" "${_root}/manifest.json"
        "${_root}/../../scripts/build_fluent_theme.py" ${_svgs})
    execute_process(COMMAND "${Python3_EXECUTABLE}" "${_root}/../../scripts/build_fluent_theme.py" --out "${OUT_DIR}"
        RESULT_VARIABLE _rc OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
    if(NOT _rc EQUAL 0)
        message(FATAL_ERROR "build_fluent_theme.py failed: ${_out}${_err}")
    endif()
    file(GLOB_RECURSE _files "${OUT_DIR}/*")
    list(SORT _files)
    set(${OUT_FILES} ${_files} PARENT_SCOPE)
endfunction()
