# CMakeLists.txt - modularised dcc compiler (separate compilation).
#
# Compiles each module translation unit (dcc.c and the dcc_*.c files, all of
# which include the umbrella header dcc.h) and links them into the `dcc`
# executable.
#
# Typical use from the repo root:
#   cmake -S src/dcc -B build/dcc
#   cmake --build build/dcc
# By default the binary is placed at the repository root as `dcc`, matching the
# toolchain conventions (ma.sh / scripts/runall.py expect ./dcc).

cmake_minimum_required(VERSION 3.10)
project(dcc C)
if(CMAKE_VERSION VERSION_LESS 3.12)
    find_package(PythonInterp 3 REQUIRED)
    set(DCC_PYTHON ${PYTHON_EXECUTABLE})
else()
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    set(DCC_PYTHON ${Python3_EXECUTABLE})
endif()

add_custom_target(dcc_version_header
    COMMAND ${DCC_PYTHON} ${CMAKE_CURRENT_SOURCE_DIR}/../../scripts/generate-version.py
            --output ${CMAKE_CURRENT_BINARY_DIR}/dcc_version.h
    BYPRODUCTS ${CMAKE_CURRENT_BINARY_DIR}/dcc_version.h
    VERBATIM)

option(DCC_ENABLE_COVERAGE "Build dcc with Clang source coverage instrumentation" OFF)
set(DCC_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/../.." CACHE PATH
    "Directory in which to place the dcc executable")

option(DCC_STAGE_WINDOWS_ASAN "Stage the selected Clang's Windows ASan DLL" OFF)
if(WIN32 AND DCC_STAGE_WINDOWS_ASAN)
    execute_process(COMMAND "${CMAKE_C_COMPILER}" --print-resource-dir
        OUTPUT_VARIABLE asan_resource_dir OUTPUT_STRIP_TRAILING_WHITESPACE
        RESULT_VARIABLE asan_resource_result)
    if(NOT asan_resource_result STREQUAL "0" OR asan_resource_dir STREQUAL "")
        message(FATAL_ERROR "Could not locate the selected Clang's ASan runtime")
    endif()
    # Some Clang versions use a static sanitizer runtime. Copy the dynamic
    # runtime beside the executables when the selected toolchain provides it.
    file(GLOB asan_dlls "${asan_resource_dir}/lib/*/clang_rt.asan_dynamic-*.dll")
    foreach(asan_dll IN LISTS asan_dlls)
        file(COPY "${asan_dll}" DESTINATION "${CMAKE_CURRENT_BINARY_DIR}")
        file(COPY "${asan_dll}" DESTINATION "${DCC_RUNTIME_OUTPUT_DIRECTORY}")
    endforeach()
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# Module translation units. Each is compiled separately and linked together;
# all of them #include the umbrella header dcc.h.
set(DCC_SOURCES
    dcc.c               # driver + main()
    dcc_state.c         # definitions of the shared globals
    dcc_asmname.c
    dcc_diag_emit.c
    dcc_preproc.c
    dcc_pp_expr.c      # preprocessor #if/#elif expression evaluator
    dcc_global_scan.c  # whole-file global write/address pre-scan
    dcc_types.c
    dcc_ctype.c         # the table of derived types and its declarator reader
    dcc_constexpr.c
    dcc_symbols.c
    dcc_fold.c
    dcc_expr.c
    dcc_decl.c
    dcc_declarator.c    # one front end for function-scope declarators (scan, emit, probe, static)
    dcc_stmt.c
    dcc_func.c
    dcc_global_init.c   # file-scope object initializer parsing (split from dcc_func.c)
    dcc_array_narrow.c  # conservative byte-narrowing proof
    dcc_licm.c          # loop-invariant code motion / CSE
    dcc_data.c
    dcc_ast.c           # function-local AST (arena + nodes)
    dcc_ast_build.c     # function-local AST builder
    dcc_ast_metadata.c  # non-emitting function-body metadata replay
    dcc_ast_classify.c           # AST classifiers / type & lvalue resolvers
    dcc_ast_support.c   # AST support dispatch, calls/structs/folds
    dcc_ast_capture.c      # AST initializer capture and inline metadata
    dcc_ast_stmt_classify.c      # AST statement/condition classification gates
    dcc_ast_stmt_meta.c     # AST statement parsing/sizing metadata
    dcc_ast_bind_audit.c    # nested declarations bound at build, persistent ids, published at install; DCC_BIND_AUDIT audit
    dcc_s3p1.c              # per-function declaration records by source position (scan 1), scope ends; DCC_S3P1_VERIFY check
    dcc_s3p4.c              # callee identity of every cloned inline-body identifier, shadow-checked against the name path; DCC_S3P4_VERIFY
    dcc_ast_sizeof.c        # proven int demotion of sizeof-derived terms
    dcc_mir.c               # MIR lowering, metadata repair, and analysis
    dcc_mir_verify.c
    dcc_mir_emit_common.c
    dcc_mir_homed_cfg.c
    dcc_mir_machine_emit.c # scheduled Z80 machine-template emission
    dcc_mir_kview.c        # digest-gated recorded MIR for the exact kernels
    dcc_mir_machine_aggregate_checks.c # strict aggregate check schedules
    dcc_mir_machine_attention.c # strict attention-kernel schedules
    dcc_mir_machine_runtime_runners.c # strict runtime/file/system schedules
    dcc_mir_machine_interpreter_runners.c # strict interpreter/parser schedules
    dcc_mir_machine_call_runners.c # strict call/control orchestration schedules
    dcc_mir_machine_validation_runners.c # strict scope/wide validation schedules
    dcc_mir_machine_endgame.c # strict endgame machine schedules
    dcc_mir_machine_float_reports.c # strict float report/check schedules
    dcc_mir_machine_numeric.c # strict numeric kernel schedules
    dcc_mir_machine_scanners.c # strict scanner/parser schedules
    dcc_mir_machine_containers.c # array/stack/append/row-store kernels
    dcc_mir_machine_wide_records.c # wide-value and record-oriented kernels
    dcc_mir_machine_structural_checks.c # structural/literal validation kernels
    dcc_mir_machine_float_recursion.c # float polynomial and recursive kernels
    dcc_mir_machine_byte_scans.c # byte/row scanning and fill kernels
    dcc_mir_machine_constant_folding.c # constant-folding and result-switch kernels
    dcc_mir_select.c
    dcc_mir_schedule.c      # diagnostic sparse live-segment scheduler
    dcc_mir_spilled_cfg.c
    dcc_mir_stream.c        # transactional in-memory candidate streams
    dcc_mir_target.c        # diagnostic Z80 constraints and template costs
)

add_executable(dcc ${DCC_SOURCES} dcc.h dcc_ast_internal.h
                   dcc_preproc_internal.h dcc_mir.h
                   dcc_mir_machine_internal.h)
add_dependencies(dcc dcc_version_header)
target_include_directories(dcc PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR})

if(DCC_ENABLE_COVERAGE)
    if(NOT CMAKE_C_COMPILER_ID MATCHES "Clang|AppleClang")
        message(FATAL_ERROR "DCC_ENABLE_COVERAGE currently requires Clang")
    endif()
    target_compile_options(dcc PRIVATE
        -Wall -Wextra -O0 -g -fprofile-instr-generate -fcoverage-mapping)
    set_property(TARGET dcc APPEND_STRING PROPERTY
        LINK_FLAGS " -fprofile-instr-generate")
elseif(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang|AppleClang")
    target_compile_options(dcc PRIVATE -Wall -Wextra -O2)
endif()

# Place the built binary at the repository root as ./dcc so the existing
# ma.sh / scripts/runall.py harness (which calls ./dcc) keeps working unchanged.
set_target_properties(dcc PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${DCC_RUNTIME_OUTPUT_DIRECTORY})

option(DCC_BUILD_MIR_TESTS "Build host-side MIR verifier regressions" OFF)
if(DCC_BUILD_MIR_TESTS)
    enable_testing()
    set(DCC_MIR_TEST_SOURCES ${DCC_SOURCES})
    list(REMOVE_ITEM DCC_MIR_TEST_SOURCES dcc.c)
    add_executable(mir-verify-test
        ../../tests/host/mir_verify.c ${DCC_MIR_TEST_SOURCES})
    target_include_directories(mir-verify-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_BINARY_DIR})
    add_executable(mir-scalar-dag-test
        ../../tests/host/mir_scalar_dag.c ${DCC_MIR_TEST_SOURCES})
    target_include_directories(
        mir-scalar-dag-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_BINARY_DIR})
    add_executable(mir-selector-isolation-test
        ../../tests/host/mir_selector_isolation.c
        ${DCC_MIR_TEST_SOURCES})
    target_include_directories(
        mir-selector-isolation-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_BINARY_DIR})
    add_executable(mir-consteval-isolation-test
        ../../tests/host/mir_consteval_isolation.c
        ${DCC_MIR_TEST_SOURCES})
    target_include_directories(
        mir-consteval-isolation-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_BINARY_DIR})
    add_executable(mir-vla-smooth-isolation-test
        ../../tests/host/mir_vla_smooth_isolation.c
        ${DCC_MIR_TEST_SOURCES})
    target_include_directories(
        mir-vla-smooth-isolation-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_BINARY_DIR})
    foreach(test_target mir-verify-test mir-scalar-dag-test
            mir-selector-isolation-test mir-consteval-isolation-test
            mir-vla-smooth-isolation-test)
        add_dependencies(${test_target} dcc_version_header)
    endforeach()
    target_compile_definitions(
        mir-vla-smooth-isolation-test PRIVATE
        DCC_MIR_VLA_SMOOTH_ISOLATION_TEST=1)
    if(DCC_ENABLE_COVERAGE)
        target_compile_options(mir-verify-test PRIVATE
            -Wall -Wextra -O0 -g -fprofile-instr-generate -fcoverage-mapping)
        set_property(TARGET mir-verify-test APPEND_STRING PROPERTY
            LINK_FLAGS " -fprofile-instr-generate")
        target_compile_options(mir-scalar-dag-test PRIVATE
            -Wall -Wextra -O0 -g -fprofile-instr-generate -fcoverage-mapping)
        set_property(TARGET mir-scalar-dag-test APPEND_STRING PROPERTY
            LINK_FLAGS " -fprofile-instr-generate")
        target_compile_options(mir-selector-isolation-test PRIVATE
            -Wall -Wextra -O0 -g -fprofile-instr-generate -fcoverage-mapping)
        set_property(TARGET mir-selector-isolation-test APPEND_STRING PROPERTY
            LINK_FLAGS " -fprofile-instr-generate")
        target_compile_options(mir-consteval-isolation-test PRIVATE
            -Wall -Wextra -O0 -g -fprofile-instr-generate -fcoverage-mapping)
        set_property(TARGET mir-consteval-isolation-test APPEND_STRING PROPERTY
            LINK_FLAGS " -fprofile-instr-generate")
        target_compile_options(mir-vla-smooth-isolation-test PRIVATE
            -Wall -Wextra -O0 -g -fprofile-instr-generate -fcoverage-mapping)
        set_property(TARGET mir-vla-smooth-isolation-test APPEND_STRING PROPERTY
            LINK_FLAGS " -fprofile-instr-generate")
    endif()
    add_test(NAME mir-verify COMMAND mir-verify-test)
    add_test(NAME mir-use-queries COMMAND mir-verify-test --use-query-proof)
    add_test(NAME mir-bitset-layout COMMAND mir-verify-test --bitset-proof)
    add_test(NAME mir-scalar-dag COMMAND mir-scalar-dag-test)
    add_test(
        NAME mir-selector-isolation COMMAND mir-selector-isolation-test)
    add_test(
        NAME mir-consteval-isolation COMMAND mir-consteval-isolation-test)
    add_test(
        NAME mir-vla-smooth-isolation
        COMMAND mir-vla-smooth-isolation-test)
endif()
