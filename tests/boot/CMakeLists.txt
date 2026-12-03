# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Grekto
# Wave 39 / lot B (start-up of a single old core): the system time zone is read without walking /usr/share/zoneinfo (boot-zone) and the catalogues
# are not all opened to find out whether one language is installed (boot-language). They use the test hooks (counters), so they are built only with
# EXPLORER_TEST_HOOKS.
foreach(_t IN ITEMS zone language)
    set(_src tst_boot_${_t}.cpp)
    if(_t STREQUAL "language")
        set(_src tst_boot_lang.cpp)
    endif()
    add_executable(tst_boot_${_t} ${_src})
    target_compile_options(tst_boot_${_t} PRIVATE -fexceptions)
    target_include_directories(tst_boot_${_t} PRIVATE ${PROJECT_SOURCE_DIR}/pcmanfm)
    target_compile_definitions(tst_boot_${_t} PRIVATE APP_QM_DIR="${PROJECT_BINARY_DIR}/pcmanfm")
    target_link_libraries(tst_boot_${_t} PRIVATE pcmanfm-core Qt6::Test)
    add_test(NAME boot-${_t} COMMAND tst_boot_${_t})
    set_tests_properties(boot-${_t} PROPERTIES TIMEOUT 300 LABELS "w39-boot"
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_LOGGING_RULES=qt.qpa.*=false;LC_ALL=C.UTF-8;LD_LIBRARY_PATH=${_private_fm_prefix}/lib:$ENV{LD_LIBRARY_PATH}")
endforeach()
