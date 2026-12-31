find_package(Threads REQUIRED)

llama_add_compile_flags()

# Optional args:
# - LINK: libraries to link against (defaults to llama-common, which also brings llama)
function(llama_build source)
    set(options)
    set(oneValueArgs)
    set(multiValueArgs LINK)
    cmake_parse_arguments(LLAMA_BUILD "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    set(TEST_SOURCES ${source} ${LLAMA_BUILD_UNPARSED_ARGUMENTS})

    if (NOT LLAMA_BUILD_LINK)
        set(LLAMA_BUILD_LINK llama-common)
    endif()

    if (DEFINED LLAMA_TEST_NAME)
        set(TEST_TARGET ${LLAMA_TEST_NAME})
    else()
        get_filename_component(TEST_TARGET ${source} NAME_WE)
    endif()

    add_executable(${TEST_TARGET} ${TEST_SOURCES})
    target_compile_features(${TEST_TARGET} PRIVATE cxx_std_17)
    target_link_libraries(${TEST_TARGET} PRIVATE ${LLAMA_BUILD_LINK})
    if (LLAMA_TESTS_INSTALL)
        install(TARGETS ${TEST_TARGET} RUNTIME)
    endif()
endfunction()

function(llama_test target)
    include(CMakeParseArguments)
    set(options)
    set(oneValueArgs NAME LABEL WORKING_DIRECTORY)
    set(multiValueArgs ARGS)
    cmake_parse_arguments(LLAMA_TEST "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    if (NOT DEFINED LLAMA_TEST_LABEL)
        set(LLAMA_TEST_LABEL "main")
    endif()
    if (NOT DEFINED LLAMA_TEST_WORKING_DIRECTORY)
        set(LLAMA_TEST_WORKING_DIRECTORY .)
    endif()
    if (DEFINED LLAMA_TEST_NAME)
        set(TEST_NAME ${LLAMA_TEST_NAME})
    else()
        set(TEST_NAME ${target})
    endif()

    set(TEST_TARGET ${target})

    add_test(
        NAME ${TEST_NAME}
        WORKING_DIRECTORY ${LLAMA_TEST_WORKING_DIRECTORY}
        COMMAND $<TARGET_FILE:${TEST_TARGET}>
        ${LLAMA_TEST_ARGS})

    set_property(TEST ${TEST_NAME} PROPERTY LABELS ${LLAMA_TEST_LABEL})
endfunction()

function(llama_test_cmd target)
    include(CMakeParseArguments)
    set(options)
    set(oneValueArgs NAME LABEL WORKING_DIRECTORY)
    set(multiValueArgs ARGS)
    cmake_parse_arguments(LLAMA_TEST "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    if (NOT DEFINED LLAMA_TEST_LABEL)
        set(LLAMA_TEST_LABEL "main")
    endif()
    if (NOT DEFINED LLAMA_TEST_WORKING_DIRECTORY)
        set(LLAMA_TEST_WORKING_DIRECTORY .)
    endif()
    if (DEFINED LLAMA_TEST_NAME)
        set(TEST_NAME ${LLAMA_TEST_NAME})
    else()
        set(TEST_NAME ${target})
    endif()

    add_test(
        NAME ${TEST_NAME}
        WORKING_DIRECTORY ${LLAMA_TEST_WORKING_DIRECTORY}
        COMMAND ${target}
        ${LLAMA_TEST_ARGS})

    set_property(TEST ${TEST_NAME} PROPERTY LABELS ${LLAMA_TEST_LABEL})
endfunction()

# Builds and runs a test source file.
# Optional args:
# - NAME: name of the executable & test target (defaults to the source file name without extension)
# - LABEL: label for the test (defaults to main)
# - ARGS: arguments to pass to the test executable
# - WORKING_DIRECTORY
# - LINK: libraries to link against (defaults to llama-common, which also brings llama)
function(llama_build_and_test source)
    include(CMakeParseArguments)
    set(options)
    set(oneValueArgs NAME LABEL WORKING_DIRECTORY)
    set(multiValueArgs ARGS LINK)
    cmake_parse_arguments(LLAMA_TEST "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    set(TEST_SOURCES ${source} ${LLAMA_TEST_UNPARSED_ARGUMENTS})

    if (NOT LLAMA_TEST_LINK)
        set(LLAMA_TEST_LINK llama-common)
    endif()

    if (NOT DEFINED LLAMA_TEST_LABEL)
        set(LLAMA_TEST_LABEL "main")
    endif()
    if (NOT DEFINED LLAMA_TEST_WORKING_DIRECTORY)
        set(LLAMA_TEST_WORKING_DIRECTORY .)
    endif()
    if (DEFINED LLAMA_TEST_NAME)
        set(TEST_TARGET ${LLAMA_TEST_NAME})
    else()
        get_filename_component(TEST_TARGET ${source} NAME_WE)
    endif()

    add_executable(${TEST_TARGET} ${TEST_SOURCES})
    target_compile_features(${TEST_TARGET} PRIVATE cxx_std_17)
    if (LLAMA_TESTS_INSTALL)
        install(TARGETS ${TEST_TARGET} RUNTIME)
    endif()
    target_link_libraries(${TEST_TARGET} PRIVATE ${LLAMA_TEST_LINK})

    add_test(
        NAME ${TEST_TARGET}
        WORKING_DIRECTORY ${LLAMA_TEST_WORKING_DIRECTORY}
        COMMAND $<TARGET_FILE:${TEST_TARGET}>
        ${LLAMA_TEST_ARGS})

    set_property(TEST ${TEST_TARGET} PROPERTY LABELS ${LLAMA_TEST_LABEL})
endfunction()

# build test-tokenizer-0 target once and add many tests
llama_build(test-tokenizer-0.cpp)

llama_test(test-tokenizer-0 NAME test-tokenizer-0-bert-bge        LABEL behavior  ARGS ${PROJECT_SOURCE_DIR}/models/ggml-vocab-bert-bge.gguf)
llama_test(test-tokenizer-0 NAME test-tokenizer-0-command-r       LABEL behavior  ARGS ${PROJECT_SOURCE_DIR}/models/ggml-vocab-command-r.gguf)
llama_test(test-tokenizer-0 NAME test-tokenizer-0-deepseek-coder  LABEL behavior  ARGS ${PROJECT_SOURCE_DIR}/models/ggml-vocab-deepseek-coder.gguf)
llama_test(test-tokenizer-0 NAME test-tokenizer-0-deepseek-llm    LABEL behavior  ARGS ${PROJECT_SOURCE_DIR}/models/ggml-vocab-deepseek-llm.gguf)
llama_test(test-tokenizer-0 NAME test-tokenizer-0-falcon          LABEL behavior  ARGS ${PROJECT_SOURCE_DIR}/models/ggml-vocab-falcon.gguf)
llama_test(test-tokenizer-0 NAME test-tokenizer-0-gemma-4         LABEL behavior  ARGS ${PROJECT_SOURCE_DIR}/models/ggml-vocab-gemma-4.gguf --check-decode)
llama_test(test-tokenizer-0 NAME test-tokenizer-0-gpt-2           LABEL behavior  ARGS ${PROJECT_SOURCE_DIR}/models/ggml-vocab-gpt-2.gguf)
llama_test(test-tokenizer-0 NAME test-tokenizer-0-llama-bpe       LABEL behavior  ARGS ${PROJECT_SOURCE_DIR}/models/ggml-vocab-llama-bpe.gguf)
llama_test(test-tokenizer-0 NAME test-tokenizer-0-llama-spm       LABEL behavior  ARGS ${PROJECT_SOURCE_DIR}/models/ggml-vocab-llama-spm.gguf)
llama_test(test-tokenizer-0 NAME test-tokenizer-0-mpt             LABEL behavior  ARGS ${PROJECT_SOURCE_DIR}/models/ggml-vocab-mpt.gguf)
llama_test(test-tokenizer-0 NAME test-tokenizer-0-phi-3           LABEL behavior  ARGS ${PROJECT_SOURCE_DIR}/models/ggml-vocab-phi-3.gguf)
llama_test(test-tokenizer-0 NAME test-tokenizer-0-qwen2           LABEL behavior  ARGS ${PROJECT_SOURCE_DIR}/models/ggml-vocab-qwen2.gguf)
llama_test(test-tokenizer-0 NAME test-tokenizer-0-qwen35          LABEL behavior  ARGS ${PROJECT_SOURCE_DIR}/models/ggml-vocab-qwen35.gguf)
llama_test(test-tokenizer-0 NAME test-tokenizer-0-refact          LABEL behavior  ARGS ${PROJECT_SOURCE_DIR}/models/ggml-vocab-refact.gguf)
llama_test(test-tokenizer-0 NAME test-tokenizer-0-starcoder       LABEL behavior  ARGS ${PROJECT_SOURCE_DIR}/models/ggml-vocab-starcoder.gguf)

if (NOT WIN32)
    llama_test_cmd(
        ${CMAKE_CURRENT_SOURCE_DIR}/test-tokenizers-repo.sh
        NAME test-tokenizers-ggml-vocabs
        LABEL behavior
        WORKING_DIRECTORY ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}
        ARGS https://huggingface.co/ggml-org-dev/vocabs ${PROJECT_SOURCE_DIR}/models/ggml-vocabs
    )
endif()

if (LLAMA_LLGUIDANCE)
    llama_build_and_test(test-grammar-llguidance.cpp  LABEL "main behavior"  ARGS ${PROJECT_SOURCE_DIR}/models/ggml-vocab-llama-bpe.gguf)
endif ()

# llama_context state tests: KV and recurrent state save, load, copy, rollback
set(LLAMA_CONTEXT_TEST_SRC
    test-llama-context.cpp
    llama-context/cases-kv.cpp
    llama-context/cases-rs.cpp
    llama-context/test-case.cpp
    llama-context/test-log.cpp
    llama-context/test-runner.cpp
    llama-context/test-util.cpp
)
llama_build(${LLAMA_CONTEXT_TEST_SRC})

if (NOT WIN32 OR NOT BUILD_SHARED_LIBS)
    # these tests are disabled on Windows because they use internal functions not exported with LLAMA_API (when building with shared libraries)
    llama_build_and_test(test-unicode.cpp  LABEL behavior  LINK llama)
    llama_build_and_test(test-sampling.cpp  LABEL behavior  LINK llama)
    llama_build_and_test(test-reasoning-budget.cpp  LABEL behavior)
    llama_build_and_test(test-grammar-parser.cpp  LABEL behavior  LINK llama)
    llama_build_and_test(test-grammar-integration.cpp  LABEL behavior)
    llama_build_and_test(test-llama-grammar.cpp  LABEL behavior  LINK llama)
    llama_build_and_test(test-batch-alloc.cpp  LABEL behavior  LINK llama)
    llama_build_and_test(test-kv-access.cpp LABEL behavior LINK llama)
    target_include_directories(test-kv-access PRIVATE ${PROJECT_SOURCE_DIR}/src)
    llama_build_and_test(test-kv-cache.cpp LABEL behavior)
    target_include_directories(test-kv-cache PRIVATE ${PROJECT_SOURCE_DIR}/src)
    llama_build_and_test(test-chat.cpp  LABEL behavior  WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
    target_include_directories(test-chat PRIVATE ${PROJECT_SOURCE_DIR}/tools/server)
    target_link_libraries(test-chat PRIVATE server-context)
    llama_build_and_test(test-server-component.cpp  LABEL behavior)
    target_include_directories(test-server-component PRIVATE ${PROJECT_SOURCE_DIR}/tools/server)
    target_link_libraries(test-server-component PRIVATE server-context)
    llama_build_and_test(test-json-schema-to-grammar.cpp  LABEL behavior)

    if (NOT GGML_BACKEND_DL)
        llama_build(test-quantize-stats.cpp)
    endif()

    llama_build(test-gbnf-validator.cpp LINK llama)

    # build test-tokenizer-1-bpe target once and add many tests
    llama_build(test-tokenizer-1-bpe.cpp)

    # TODO: disabled due to slowness
    #llama_test(test-tokenizer-1-bpe NAME test-tokenizer-1-aquila     LABEL behavior  ARGS ${PROJECT_SOURCE_DIR}/models/ggml-vocab-aquila.gguf)
    #llama_test(test-tokenizer-1-bpe NAME test-tokenizer-1-falcon     LABEL behavior  ARGS ${PROJECT_SOURCE_DIR}/models/ggml-vocab-falcon.gguf)
    #llama_test(test-tokenizer-1-bpe NAME test-tokenizer-1-gpt-2      LABEL behavior  ARGS ${PROJECT_SOURCE_DIR}/models/ggml-vocab-gpt-2.gguf)
    #llama_test(test-tokenizer-1-bpe NAME test-tokenizer-1-gpt-neox   LABEL behavior  ARGS ${PROJECT_SOURCE_DIR}/models/ggml-vocab-gpt-neox.gguf)
    #llama_test(test-tokenizer-1-bpe NAME test-tokenizer-1-llama-bpe  LABEL behavior  ARGS ${PROJECT_SOURCE_DIR}/models/ggml-vocab-llama-bpe.gguf --ignore-merges)
    #llama_test(test-tokenizer-1-bpe NAME test-tokenizer-1-mpt        LABEL behavior  ARGS ${PROJECT_SOURCE_DIR}/models/ggml-vocab-mpt.gguf)
    #llama_test(test-tokenizer-1-bpe NAME test-tokenizer-1-refact     LABEL behavior  ARGS ${PROJECT_SOURCE_DIR}/models/ggml-vocab-refact.gguf)
    #llama_test(test-tokenizer-1-bpe NAME test-tokenizer-1-starcoder  LABEL behavior  ARGS ${PROJECT_SOURCE_DIR}/models/ggml-vocab-starcoder.gguf)

    # build test-tokenizer-1-spm target once and add many tests
    llama_build(test-tokenizer-1-spm.cpp)

    llama_test(test-tokenizer-1-spm  NAME test-tokenizer-1-llama-spm  LABEL behavior  ARGS ${PROJECT_SOURCE_DIR}/models/ggml-vocab-llama-spm.gguf)
    #llama_test(test-tokenizer-1-spm  NAME test-tokenizer-1-baichuan  LABEL behavior  ARGS ${PROJECT_SOURCE_DIR}/models/ggml-vocab-baichuan.gguf)

    # llama_build_and_test(test-double-float.cpp) # SLOW

endif()

llama_build(test-llama-archs.cpp)
if (GGML_CPU AND (NOT WIN32 OR NOT BUILD_SHARED_LIBS))
    llama_build(test-fp8.cpp)
    set(FP8_MODEL_DIR "${CMAKE_CURRENT_BINARY_DIR}/test-models-fp8")
    file(MAKE_DIRECTORY "${FP8_MODEL_DIR}")
    llama_test(test-llama-archs NAME test-generate-fp8-models LABEL "main behavior backend"
        ARGS -a llama -s 1 -o "${FP8_MODEL_DIR}")
    set_tests_properties(test-generate-fp8-models PROPERTIES FIXTURES_SETUP fp8-models)
    llama_test(test-fp8 NAME test-fp8-requantize LABEL "main behavior backend"
        ARGS --models "${FP8_MODEL_DIR}")
    llama_test(test-fp8 NAME test-fp8-kv LABEL "main behavior backend"
        ARGS --models "${FP8_MODEL_DIR}" --kv)
    set_tests_properties(test-fp8-requantize test-fp8-kv PROPERTIES FIXTURES_REQUIRED fp8-models)
endif()

set(MODEL_DIR "${CMAKE_CURRENT_BINARY_DIR}/test-models/")
file(MAKE_DIRECTORY "${MODEL_DIR}")

llama_test(
    test-llama-archs
    NAME test-generate-models
    LABEL "main behavior backend"
    ARGS -o "${MODEL_DIR}"
)
set_tests_properties(test-generate-models PROPERTIES
    FIXTURES_SETUP generate-models
)

# Target model for test-speculative-rejection-sampling
set(SPEC_TARGET_DIR "${CMAKE_CURRENT_BINARY_DIR}/test-speculative-models/target")
file(MAKE_DIRECTORY "${SPEC_TARGET_DIR}")
llama_test(
    test-llama-archs
    NAME test-generate-speculative-target
    LABEL main
    ARGS -a llama -s 999 -o "${SPEC_TARGET_DIR}"
)
set_tests_properties(
    test-generate-speculative-target
    PROPERTIES FIXTURES_SETUP speculative-model
)

# To avoid recreating the model use the fixture exclude any option:
# -FA "^speculative-model$"
llama_build_and_test(test-speculative-rejection-sampling.cpp ARGS
    -m "${SPEC_TARGET_DIR}/llama-dense.gguf")
set_tests_properties(test-speculative-rejection-sampling PROPERTIES FIXTURES_REQUIRED speculative-model)

# Test context state handling across all architectures, using the generated dummy models
llama_test(
    test-llama-context
    LABEL "main behavior backend"
    ARGS --models "${MODEL_DIR}"
)
# abort on graph reallocations that the initial reserve should have covered
set_tests_properties(test-llama-context PROPERTIES
    FIXTURES_REQUIRED generate-models
    ENVIRONMENT "GGML_SCHED_DEBUG_REALLOC=1"
)

llama_build(test-fusion.cpp)

llama_build_and_test(test-chat-peg-parser.cpp peg-parser/simple-tokenize.cpp  LABEL behavior)
llama_build_and_test(test-jinja.cpp  LABEL behavior)
llama_test(test-jinja  NAME test-jinja-py  ARGS -py  LABEL "python behavior")
llama_test_cmd(python3
    NAME test-conversion-fp8
    LABEL "python behavior"
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
    ARGS -m unittest discover -s tests -p test_conversion_fp8.py -v
)
llama_test_cmd(python3
    NAME test-kv-cache-scales
    LABEL "python behavior"
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
    ARGS -m unittest discover -s tests -p test_kv_cache_scales.py -v
)
llama_build_and_test(test-json-schema.cpp  LABEL behavior)
llama_build_and_test(test-chat-auto-parser.cpp  LABEL behavior  WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
llama_build_and_test(test-chat-template.cpp  LABEL behavior)
# debug tool for chat template differential analysis (not registered as a test, run it manually)
llama_build(test-chat-analysis.cpp)
llama_build_and_test(test-log.cpp  LABEL behavior)
llama_build_and_test(
    test-peg-parser.cpp
    peg-parser/simple-tokenize.cpp
    peg-parser/test-basic.cpp
    peg-parser/test-gbnf-generation.cpp
    peg-parser/test-json-parser.cpp
    peg-parser/test-python-dict-parser.cpp
    peg-parser/test-unicode.cpp
    peg-parser/tests.h
    LABEL behavior
)

if (NOT ${CMAKE_SYSTEM_PROCESSOR} MATCHES "s390x")
    set(MODEL_NAME "stories15M-q4_0.gguf")
    set(MODEL_HASH "SHA256=66967fbece6dbe97886593fdbb73589584927e29119ec31f08090732d1861739")
else()
    set(MODEL_NAME "stories15M-be.Q4_0.gguf")
    set(MODEL_HASH "SHA256=9aec857937849d976f30397e97eb1cabb53eb9dcb1ce4611ba8247fb5f44c65d")
endif()
set(MODEL_DEST "${CMAKE_BINARY_DIR}/${MODEL_NAME}")

add_test(NAME test-download-model COMMAND ${CMAKE_COMMAND}
    -DREPO=ggml-org-dev/stories15M
    -DDEST=${MODEL_DEST}
    -DNAME=${MODEL_NAME}
    -DHASH=${MODEL_HASH}
    -P ${PROJECT_SOURCE_DIR}/cmake/download-models.cmake
)
set_tests_properties(test-download-model PROPERTIES FIXTURES_SETUP test-download-model)

# the context state cases against a real model, the sweep above uses the generated dummy ones
llama_test(test-llama-context  NAME test-llama-context-model  LABEL "model behavior backend"  ARGS -m "${MODEL_DEST}")
set_tests_properties(test-llama-context-model PROPERTIES FIXTURES_REQUIRED test-download-model)

llama_build_and_test(test-thread-safety.cpp  LABEL "main backend"  ARGS -m "${MODEL_DEST}" -ngl 99 -p "The meaning of life is" -n 128 -c 256 -ub 32 -np 4 -t 2)
set_tests_properties(test-thread-safety PROPERTIES FIXTURES_REQUIRED test-download-model)

llama_build_and_test(test-arg-parser.cpp  LABEL behavior)
llama_build_and_test(test-model-resolution.cpp  LABEL behavior)
# the test serves its repos from an httplib server, and the library links it privately
target_link_libraries(test-model-resolution PRIVATE cpp-httplib)

if (NOT LLAMA_SANITIZE_ADDRESS AND NOT GGML_SCHED_NO_REALLOC)
  # TODO: repair known memory leaks
  llama_build_and_test(test-opt.cpp  LABEL "main behavior backend"  LINK ggml)
endif()
if (GGML_METAL AND NOT GGML_BACKEND_DL)
    # calls the Metal backend's graph optimizer and fusion table directly
    llama_build_and_test(test-metal-graph-optimize.cpp  LABEL "main behavior backend"  LINK ggml ggml-metal)
    target_include_directories(test-metal-graph-optimize PRIVATE ${PROJECT_SOURCE_DIR}/ggml/src ${PROJECT_SOURCE_DIR}/ggml/src/ggml-metal)
endif()

llama_build(test-backend-ops.cpp LINK ggml Threads::Threads)

llama_build_and_test(test-backend-tensor.cpp LINK ggml)
llama_build_and_test(test-sleep.cpp LINK ggml)
llama_build_and_test(test-backend-sched.cpp LINK ggml)

if (BUILD_SHARED_LIBS)
    llama_build_and_test(test-llama-mmap.cpp ${PROJECT_SOURCE_DIR}/src/llama-impl.cpp ${PROJECT_SOURCE_DIR}/src/llama-mmap.cpp LABEL behavior)
    target_compile_definitions(test-llama-mmap PRIVATE LLAMA_BUILD)
else()
    llama_build_and_test(test-llama-mmap.cpp LABEL behavior)
endif()

llama_build_and_test(test-tiled-mulmat.cpp  LABEL "main behavior backend"  LINK ggml)
llama_build_and_test(test-model-load-cancel.cpp LABEL "model behavior")
llama_build_and_test(test-autorelease.cpp       LABEL "model behavior")
llama_build_and_test(test-backend-sampler.cpp   LABEL "model behavior backend")

if (APPLE)
    llama_build(test-rset-release.cpp)
    llama_build_and_test(test-host-buffer-release.cpp LINK ggml)
endif()

if (NOT GGML_BACKEND_DL AND GGML_CPU)
    # these tests use the backends directly and cannot be built with dynamic loading
    llama_build_and_test(test-barrier.cpp  LABEL "main behavior"  LINK ggml)
    llama_build_and_test(test-quantize-fns.cpp  LABEL "main behavior"  LINK ggml)
    llama_build_and_test(test-quantize-perf.cpp  LABEL "main behavior backend"  LINK ggml)
    llama_build_and_test(test-rope.cpp  LABEL "main behavior backend"  LINK ggml)
    llama_build_and_test(test-col2im-1d.cpp  LABEL "main behavior backend"  LINK ggml)
    llama_build_and_test(test-conv-1d.cpp  LABEL "main behavior backend"  LINK ggml)
    llama_build_and_test(test-gelu-quick.cpp  LABEL "main behavior backend"  LINK ggml)
endif()

# libmtmd
llama_build_and_test(test-mtmd-c-api.c  LABEL behavior  LINK mtmd)

llama_build_and_test(test-mtmd-impl.cpp  LABEL behavior  LINK mtmd llama-common)

# GGUF model data fetcher library for tests that need real model metadata
# Only compile when cpp-httplib has SSL support (CPPHTTPLIB_OPENSSL_SUPPORT)
if (TARGET cpp-httplib)
    get_target_property(_cpp_httplib_defs cpp-httplib INTERFACE_COMPILE_DEFINITIONS)
    if (_cpp_httplib_defs MATCHES "CPPHTTPLIB_OPENSSL_SUPPORT")
        add_library(gguf-model-data STATIC gguf-model-data.cpp)
        target_link_libraries(gguf-model-data PRIVATE llama-common cpp-httplib)
        target_include_directories(gguf-model-data PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

        add_executable(test-gguf-model-data test-gguf-model-data.cpp)
        target_link_libraries(test-gguf-model-data PRIVATE gguf-model-data llama-common)
        llama_test(test-gguf-model-data  LABEL "model behavior")

        # test-quant-type-selection requires gguf-model-data for remote model metadata
        llama_build_and_test(test-quant-type-selection.cpp  LABEL "model behavior"  LINK llama)
        target_link_libraries(test-quant-type-selection PRIVATE gguf-model-data)
        target_compile_definitions(test-quant-type-selection PRIVATE
            SNAPSHOT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/snapshots")
    endif()
endif()

# dummy executable - not installed
get_filename_component(TEST_TARGET test-c.c NAME_WE)
add_executable(${TEST_TARGET} test-c.c)
target_link_libraries(${TEST_TARGET} PRIVATE llama)

if (NOT LLAMA_USE_SYSTEM_GGML)
    # Needs non-public ggml-impl.h
    llama_build_and_test(test-gguf.cpp  LABEL behavior  LINK ggml)

    # Needs non-public ggml{,-backend}-impl.h
    llama_build_and_test(test-alloc.cpp  LABEL "behavior backend"  LINK ggml)
endif()

llama_build(test-export-graph-ops.cpp)
if (TARGET gguf-model-data)
    target_link_libraries(test-export-graph-ops PRIVATE gguf-model-data)
    target_compile_definitions(test-export-graph-ops PRIVATE LLAMA_HF_FETCH)
endif()

if (LLAMA_AGENT_RUNTIME)
    if (NOT ANDROID)
        add_executable(test-agent-http-host-transport test-agent-http-host-transport.cpp)
        target_include_directories(test-agent-http-host-transport PRIVATE ${PROJECT_SOURCE_DIR})
        target_link_libraries(test-agent-http-host-transport PRIVATE llama-agent-runtime-engine)
        add_test(NAME test-agent-http-host-transport COMMAND test-agent-http-host-transport)
        set_property(TEST test-agent-http-host-transport PROPERTY LABELS "agent;http;model-free")
    endif()
    if (LLAMA_AGENT_STORAGE_SQLITE AND NOT ANDROID)
        add_executable(test-agent-research-sqlite test-agent-research-sqlite.cpp)
        target_include_directories(test-agent-research-sqlite PRIVATE ${PROJECT_SOURCE_DIR})
        target_link_libraries(test-agent-research-sqlite PRIVATE llama-agent-data)
        add_test(NAME test-agent-research-sqlite COMMAND test-agent-research-sqlite)
        set_property(TEST test-agent-research-sqlite PROPERTY LABELS "agent;research;model-free")
        add_executable(test-agent-android-resource-catalog test-agent-android-resource-catalog.cpp
            ${PROJECT_SOURCE_DIR}/examples/llama.android/lib/src/main/cpp/agent_android_resource_catalog.cpp)
        target_include_directories(test-agent-android-resource-catalog PRIVATE ${PROJECT_SOURCE_DIR})
        target_link_libraries(test-agent-android-resource-catalog PRIVATE llama-agent-resource llama-agent-storage-sqlite llama-agent-core llama-agent-tooling)
        add_test(NAME test-agent-android-resource-catalog COMMAND test-agent-android-resource-catalog)
        set_property(TEST test-agent-android-resource-catalog PROPERTY LABELS "agent;android;model-free")
    endif()
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    add_test(NAME test-agent-flydelta-dose-summary
        COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/test-agent-flydelta-dose-summary.py)
    set_property(TEST test-agent-flydelta-dose-summary PROPERTY LABELS "agent;flydelta;model-free")
    add_test(NAME test-agent-flydelta-dose-runner
        COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/test-agent-flydelta-dose-runner.py)
    set_property(TEST test-agent-flydelta-dose-runner PROPERTY LABELS "agent;flydelta;model-free")
    foreach(TEST_SOURCE
        test-agent-contract.cpp
        test-agent-semi-oracle.cpp
        test-agent-cognitive-mode.cpp
        test-agent-prepared-generation.cpp
        test-agent-model-profile.cpp
        test-agent-model-catalog.cpp
        test-agent-model-profile-cache.cpp
        test-agent-continuation.cpp
        test-agent-research-contract.cpp
        test-agent-research-driver.cpp
        test-agent-workflow-recovery.cpp
        test-agent-synthesis-state.cpp
        test-agent-method-phases.cpp
        test-agent-continuation-control.cpp
        test-agent-investigation-context.cpp
        test-agent-response-protocol.cpp
        test-agent-runtime-json.cpp
        test-agent-dataset-json.cpp
        test-agent-tool-payload-contracts.cpp
        test-agent-chat-routing.cpp
        test-agent-context-management.cpp
        test-agent-context-allocation.cpp
        test-agent-context-config.cpp
        test-agent-resource-chunker.cpp
        test-agent-resource-retention.cpp
        test-agent-resource-catalog-cozo.cpp
        test-agent-loop.cpp
        test-agent-tool-failure.cpp
        test-agent-tool-rounds.cpp
        test-agent-memory-search-fallback.cpp
        test-memory-learning.cpp
        test-agent-learning-ingress.cpp
        test-agent-learning-observation.cpp
        test-agent-learning-domain-policy.cpp
        test-agent-learning-cause.cpp
        test-agent-adaptation-evidence.cpp
        test-agent-adaptation-evidence-routing.cpp
        test-agent-synthetic-tool-cases.cpp
        test-agent-learning-case.cpp
        test-agent-learning-transaction.cpp
        test-agent-concept-candidate-index.cpp
        test-agent-concept-input-routing.cpp
        test-agent-training-candidate.cpp
        test-agent-flydelta-training-admission.cpp
        test-agent-auto-training-trigger.cpp
        test-agent-learning-corpus.cpp
        test-agent-learning-trainer.cpp
        test-agent-learning-worker.cpp
        test-agent-learning-lifecycle.cpp
        test-agent-learning-adapter.cpp
        test-agent-learning-adapter-import.cpp
        test-agent-learning-evaluation.cpp
        test-agent-flydelta.cpp
        test-agent-flydelta-contracts.cpp
        test-agent-flydelta-experiment.cpp
        test-agent-flydelta-evidence.cpp
        test-agent-flydelta-basis.cpp
        test-agent-flydelta-concept.cpp
        test-agent-flydelta-oracles.cpp
        test-agent-flydelta-teaching-material.cpp
        test-agent-flydelta-training.cpp
        test-agent-flydelta-training-corpus.cpp
        test-agent-flydelta-job.cpp
        test-agent-flydelta-queue.cpp
        test-agent-flydelta-collection.cpp
        test-agent-flydelta-worker.cpp
        test-agent-flydelta-worker-budget.cpp
        test-agent-flydelta-pipeline.cpp
        test-agent-flydelta-gate.cpp
        test-agent-flydelta-promotion.cpp
        test-agent-flydelta-overlay.cpp
        test-agent-flydelta-activation.cpp
        test-agent-flydelta-deployment.cpp
        test-agent-flydelta-sparse-cvec.cpp
        test-agent-flydelta-sideband.cpp
        test-agent-flydelta-sideband-review-store.cpp
        test-agent-flydelta-capture-manifest.cpp
        test-agent-flydelta-repair-deltas.cpp
        test-agent-flydelta-representation-diagnostics.cpp
        test-agent-flydelta-batch-benchmark.cpp
        test-agent-flydelta-dose-controller.cpp
        test-agent-flydelta-evidence-depth.cpp
        test-agent-flydelta-aggregation.cpp
        test-agent-flydelta-direction-search.cpp
        test-agent-flydelta-candidate-lifecycle.cpp
        test-agent-flydelta-runtime-observer.cpp
        test-agent-flydelta-server-binding.cpp
        test-agent-flydelta-resource-scope.cpp
        test-agent-flydelta-state-codec.cpp
test-agent-flydelta-layer-search.cpp
test-agent-flydelta-scale-search.cpp
test-agent-flydelta-alpha-response-search.cpp
        test-agent-flydelta-intervention-region-search.cpp
        test-agent-flydelta-whirlpool-search.cpp
        test-agent-flydelta-whirlpool-ab.cpp
        test-agent-flydelta-search-pipeline.cpp
        test-agent-flydelta-coefficient-search.cpp
        test-agent-flydelta-residual-dose.cpp
        test-agent-flydelta-deep-search.cpp
        test-agent-flydelta-progress-anchor-adviser.cpp
        test-agent-flydelta-outcome-guidance.cpp
        test-agent-flydelta-guidance-qualification.cpp
        test-agent-flydelta-artifact-lifecycle.cpp
        test-agent-flydelta-hidden-state-hook.cpp
        test-agent-flydelta-layer-discovery.cpp
        test-agent-flydelta-two-pass.cpp
        test-agent-flydelta-artifact-store.cpp
        test-agent-flydelta-evaluator.cpp
        test-agent-flydelta-experiment-orchestration.cpp
        test-agent-flydelta-sideband-controller.cpp
        test-agent-flydelta-representation-augmentation.cpp
        test-agent-model-facing-tool-chain.cpp
        test-agent-resource-read-binding.cpp
        test-memory-policy.cpp
        test-memory-store.cpp
        test-memory-retrieval.cpp
        test-memory-context.cpp
        test-memory-tool-service.cpp
        test-memory-cozo.cpp
        test-plan-context.cpp
        test-plan-goal.cpp
        test-plan-json.cpp
        test-plan-store.cpp
        test-plan-sqlite-continuation.cpp
        test-plan-cozo.cpp
        test-reflection-json.cpp
        test-tool-adapters.cpp
        test-agent-openapi-provider.cpp
        test-tool-catalog.cpp
        test-tool-chat-bridge.cpp
        test-tool-registry.cpp
        test-agent-tool-output-codec.cpp
        test-agent-dsl-grammar.cpp
        test-tool-family-index.cpp
        test-tool-navigation.cpp
        test-agent-clangd-protocol.cpp
        test-agent-project-file-watch.cpp
        test-agent-project-sources.cpp
        test-agent-code-projection.cpp
        test-agent-native-crash.cpp
        test-agent-native-crash-smoke.cpp
        test-agent-native-crash-cdb-smoke.cpp
        test-agent-config-bootstrap.cpp
        test-agent-alc-config.cpp
        test-agent-factorized-cvec-config.cpp
        test-agent-investigation-config.cpp
        test-agent-investigation-http.cpp
        test-agent-daemon-tool-events.cpp
        test-agent-flydelta-daemon-seams.cpp
        test-agent-bootstrap.cpp
        test-agent-artifact.cpp
        test-agent-artifact-sources.cpp
        test-agent-route-compiler.cpp
        test-agent-workflow-grounding.cpp
        test-agent-execution-envelope.cpp
        test-agent-daemon-scope.cpp
        test-agent-web-presentation.cpp
        test-agent-mcp-app-bridge.cpp
    )
        # This contract drives llama's private grammar implementation directly.
        # The required internal symbols are intentionally not exported by the
        # Windows shared llama DLL, matching the core internal-test policy above.
        if (TEST_SOURCE STREQUAL "test-agent-dsl-grammar.cpp" AND WIN32 AND BUILD_SHARED_LIBS)
            continue()
        endif()
        # The Cozo plan-store test references the optional implementation,
        # which is only compiled when the plan Cozo backend is enabled.
        if (TEST_SOURCE STREQUAL "test-plan-cozo.cpp" AND NOT LLAMA_PLAN_COZO)
            continue()
        endif()
        if (TEST_SOURCE STREQUAL "test-plan-sqlite-continuation.cpp" AND NOT LLAMA_AGENT_STORAGE_SQLITE)
            continue()
        endif()
        if (TEST_SOURCE STREQUAL "test-memory-cozo.cpp" AND NOT LLAMA_MEMORY_COZO)
            continue()
        endif()
        get_filename_component(TEST_NAME ${TEST_SOURCE} NAME_WE)
        llama_build_and_test(${TEST_SOURCE})
        if (TEST_NAME STREQUAL "test-agent-response-protocol")
            # Keep this contract independent of runtime implementation libraries.
            target_link_libraries(${TEST_NAME} PRIVATE llama-agent-protocol)
        else()
            target_link_libraries(${TEST_NAME} PRIVATE llama-agent-core)
        endif()
        if (TEST_NAME STREQUAL "test-agent-flydelta-residual-dose")
            set_property(TEST ${TEST_NAME} APPEND PROPERTY LABELS "agent;flydelta;model-free")
        endif()
        if (TEST_NAME MATCHES "^test-agent-flydelta-(queue|collection)$")
            set_property(TEST ${TEST_NAME} APPEND PROPERTY LABELS "agent;flydelta;model-free;recovery")
        endif()
        if (TEST_NAME MATCHES "^test-(agent-workflow-grounding|plan-cozo|plan-sqlite-continuation)$")
            set_property(TEST ${TEST_NAME} APPEND PROPERTY LABELS "agent;model-free;orchestration")
        endif()
        if (TEST_NAME STREQUAL "test-agent-artifact-sources")
            target_link_libraries(${TEST_NAME} PRIVATE vendor::hash)
        endif()
        if (TEST_NAME STREQUAL "test-agent-flydelta-collection")
            target_link_libraries(${TEST_NAME} PRIVATE vendor::hash)
        endif()
        if (TEST_NAME STREQUAL "test-agent-flydelta-progress-anchor-adviser")
            target_link_libraries(${TEST_NAME} PRIVATE vendor::hash)
        endif()
        if (TEST_NAME STREQUAL "test-agent-openapi-provider")
            target_sources(${TEST_NAME} PRIVATE test-agent-openalex-provider.cpp)
            target_include_directories(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR})
            target_compile_definitions(${TEST_NAME} PRIVATE LLAMA_AGENT_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
            target_link_libraries(${TEST_NAME} PRIVATE llama-agent-runtime-support llama-agent-tool-provider)
        endif()
        if (TEST_NAME MATCHES "^test-agent-(research-driver|workflow-recovery)$")
            target_include_directories(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR})
            target_link_libraries(${TEST_NAME} PRIVATE llama-agent-runtime-host)
            set_property(TEST ${TEST_NAME} APPEND PROPERTY LABELS "agent;model-free;orchestration")
            if (TEST_NAME STREQUAL "test-agent-workflow-recovery" AND LLAMA_AGENT_STORAGE_SQLITE)
                target_compile_definitions(${TEST_NAME} PRIVATE LLAMA_RECOVERY_TEST_SQLITE=1)
            endif()
        endif()
        if (TEST_NAME STREQUAL "test-tool-adapters")
            target_include_directories(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR})
            target_link_libraries(${TEST_NAME} PRIVATE vendor::hash)
        endif()
        if (TEST_SOURCE STREQUAL "test-memory-cozo.cpp")
            llama_link_cozo(${TEST_NAME})
        endif()
        # These contract tests use assert() for both checks and setup. Keep
        # assertions enabled even when the surrounding build is RelWithDebInfo.
        if (TEST_NAME MATCHES "^test-(agent-cognitive-mode|agent-loop|agent-tool-failure|agent-route-compiler|agent-execution-envelope|agent-bootstrap|agent-artifact|agent-tool-rounds|agent-openapi-provider|agent-resource-chunker|agent-resource-retention|agent-research-contract|plan-store|plan-cozo|plan-sqlite-continuation|tool-catalog|tool-adapters|tool-family-index|agent-tool-output-codec|agent-learning-corpus|agent-learning-trainer|agent-flydelta-training-admission)$")
            if (MSVC)
                target_compile_options(${TEST_NAME} PRIVATE /UNDEBUG)
            else()
                target_compile_options(${TEST_NAME} PRIVATE -UNDEBUG)
            endif()
        endif()
        if (TEST_NAME MATCHES "flydelta|concept-candidate-index|concept-input-routing")
            target_link_libraries(${TEST_NAME} PRIVATE llama-agent-flydelta)
        endif()
        if (TEST_NAME STREQUAL "test-agent-learning-ingress")
            target_include_directories(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR})
            target_link_libraries(${TEST_NAME} PRIVATE llama-agent-tool-provider llama-agent-resource llama-agent-runtime-host)
        endif()
        if (TEST_NAME STREQUAL "test-agent-alc-config" OR TEST_NAME STREQUAL "test-agent-factorized-cvec-config" OR TEST_NAME STREQUAL "test-agent-context-config")
            target_include_directories(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR})
            target_link_libraries(${TEST_NAME} PRIVATE llama-agent-runtime-support)
        endif()
        if (TEST_NAME STREQUAL "test-plan-context")
            set_property(TEST ${TEST_NAME} APPEND PROPERTY LABELS "orchestration;model-free")
        endif()
        if (TEST_NAME STREQUAL "test-agent-synthesis-state" OR TEST_NAME STREQUAL "test-agent-method-phases" OR TEST_NAME STREQUAL "test-agent-continuation-control" OR TEST_NAME STREQUAL "test-agent-investigation-context")
            target_include_directories(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR})
            set_property(TEST ${TEST_NAME} APPEND PROPERTY LABELS "agent;model-free;orchestration")
        endif()
        if (TEST_NAME STREQUAL "test-agent-chat-routing")
            target_include_directories(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR})
            target_link_libraries(${TEST_NAME} PRIVATE llama-agent-runtime-support)
        endif()
        if (TEST_NAME STREQUAL "test-agent-context-management")
            target_include_directories(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR})
            target_link_libraries(${TEST_NAME} PRIVATE llama-agent-runtime-support)
        endif()
        if (TEST_NAME MATCHES "^test-agent-investigation-(config|http)$")
            target_include_directories(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR})
            target_link_libraries(${TEST_NAME} PRIVATE llama-agent-runtime-support)
            set_property(TEST ${TEST_NAME} PROPERTY LABELS "agent;investigation;model-free")
        endif()
        if (TEST_NAME MATCHES "^test-memory-(store|retrieval|context|tool-service|cozo)$")
            target_link_libraries(${TEST_NAME} PRIVATE llama-agent-memory)
        endif()
        if (TEST_NAME MATCHES "^test-agent-(flydelta-daemon-seams|daemon-tool-events)$")
            target_include_directories(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR})
            target_link_libraries(${TEST_NAME} PRIVATE llama-agent-daemon-library)
        endif()
        if (TEST_NAME STREQUAL "test-agent-resource-chunker")
            target_link_libraries(${TEST_NAME} PRIVATE llama-agent-resource)
        endif()
        if (TEST_NAME STREQUAL "test-agent-resource-catalog-cozo")
            target_link_libraries(${TEST_NAME} PRIVATE llama-agent-resource)
            if (LLAMA_MEMORY_COZO)
                target_include_directories(${TEST_NAME} PRIVATE ${COZO_INCLUDE_DIR})
                llama_link_cozo(${TEST_NAME})
            endif()
            set_tests_properties(${TEST_NAME} PROPERTIES SKIP_RETURN_CODE 77)
        endif()
        if (TEST_NAME STREQUAL "test-agent-resource-retention")
            target_link_libraries(${TEST_NAME} PRIVATE llama-agent-resource)
            set_property(TEST ${TEST_NAME} PROPERTY LABELS "agent;resources;model-free")
        endif()
        if (TEST_NAME STREQUAL "test-agent-flydelta-oracles")
            target_include_directories(${TEST_NAME} PRIVATE
                ${PROJECT_SOURCE_DIR}/tools/agent/openapi)
            target_sources(${TEST_NAME} PRIVATE
                ${PROJECT_SOURCE_DIR}/tools/agent/openapi/agent-openapi-catalog.cpp
                ${PROJECT_SOURCE_DIR}/tools/agent/openapi/agent-openapi-flydelta-oracle.cpp
                ${PROJECT_SOURCE_DIR}/tools/agent/tooling/agent-result-view.cpp)
        endif()
        if (TEST_NAME STREQUAL "test-agent-continuation")
            target_include_directories(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR})
        endif()
        if (TEST_NAME STREQUAL "test-agent-daemon-scope" OR TEST_NAME STREQUAL "test-agent-web-presentation")
            target_include_directories(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR})
            target_link_libraries(${TEST_NAME} PRIVATE llama-agent-daemon-library)
        endif()
        if (TEST_NAME STREQUAL "test-agent-bootstrap")
            target_compile_definitions(${TEST_NAME} PRIVATE
                LLAMA_AGENT_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
        endif()
        if (TEST_NAME STREQUAL "test-agent-route-compiler")
            target_include_directories(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR})
            target_compile_definitions(${TEST_NAME} PRIVATE LLAMA_AGENT_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
            target_sources(${TEST_NAME} PRIVATE
                ${PROJECT_SOURCE_DIR}/tools/agent/runtime/agent-route-compiler.cpp
                ${PROJECT_SOURCE_DIR}/tools/agent/runtime/agent-dataset-workflow-adapter.cpp
                ${PROJECT_SOURCE_DIR}/tools/agent/runtime/agent-resource-workflow-continuation.cpp
                ${PROJECT_SOURCE_DIR}/tools/agent/runtime/agent-workflow-transition.cpp)
            target_link_libraries(${TEST_NAME} PRIVATE llama-agent-flydelta llama-agent-daemon-library)
        endif()
        if (TEST_NAME STREQUAL "test-agent-execution-envelope")
            target_include_directories(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR})
            target_link_libraries(${TEST_NAME} PRIVATE llama-agent-tool-provider)
        endif()
        if (TEST_NAME STREQUAL "test-agent-mcp-app-bridge")
            target_include_directories(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR})
            target_link_libraries(${TEST_NAME} PRIVATE llama-agent-tool-provider llama-agent-mcp-server)
            if (MSVC)
                target_compile_options(${TEST_NAME} PRIVATE /UNDEBUG)
            else()
                target_compile_options(${TEST_NAME} PRIVATE -UNDEBUG)
            endif()
        endif()
        if (TEST_NAME STREQUAL "test-agent-prepared-generation")
            target_include_directories(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR}/tools/agent/runtime)
            target_include_directories(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR}/tools/server)
            target_include_directories(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR}/tools/mtmd)
            target_link_libraries(${TEST_NAME} PRIVATE server-context vendor::hash llama-agent-flydelta)
            target_sources(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR}/tools/agent/runtime/agent-server-generation.cpp)
        endif()
        if (TEST_NAME STREQUAL "test-agent-flydelta-server-binding")
            target_include_directories(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR})
            target_include_directories(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR}/tools/agent/runtime)
            target_include_directories(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR}/tools/server)
            target_link_libraries(${TEST_NAME} PRIVATE server-context vendor::hash)
            target_sources(${TEST_NAME} PRIVATE
                ${PROJECT_SOURCE_DIR}/tools/agent/runtime/agent-alc-adapter.cpp
                ${PROJECT_SOURCE_DIR}/tools/agent/runtime/agent-server-context-host.cpp
                ${PROJECT_SOURCE_DIR}/tools/agent/runtime/agent-server-generation.cpp
                ${PROJECT_SOURCE_DIR}/tools/agent/runtime/agent-server-inference.cpp)
        endif()
        if (TEST_NAME STREQUAL "test-agent-flydelta-resource-scope")
            target_include_directories(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR})
            target_include_directories(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR}/tools/mtmd)
            target_include_directories(${TEST_NAME} PRIVATE
                ${PROJECT_SOURCE_DIR}/tools/agent/daemon)
            target_sources(${TEST_NAME} PRIVATE
                ${PROJECT_SOURCE_DIR}/tools/agent/adaptation/flydelta/resource-scope.cpp
                ${PROJECT_SOURCE_DIR}/tools/agent/adaptation/flydelta/resource-json.cpp)
            target_link_libraries(${TEST_NAME} PRIVATE llama-agent-flydelta llama-agent-resource)
        endif()
        if (TEST_NAME STREQUAL "test-agent-flydelta-state-codec")
            target_include_directories(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR})
            target_sources(${TEST_NAME} PRIVATE
                ${PROJECT_SOURCE_DIR}/tools/agent/daemon/flydelta/state-codec.cpp)
            target_link_libraries(${TEST_NAME} PRIVATE vendor::hash llama-agent-flydelta)
        endif()
        if (TEST_NAME STREQUAL "test-agent-flydelta-sparse-cvec")
            target_include_directories(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR}/tools/server)
            target_link_libraries(${TEST_NAME} PRIVATE server-context)
        endif()
        if (TEST_NAME STREQUAL "test-agent-dsl-grammar")
            target_compile_definitions(${TEST_NAME} PRIVATE NDEBUG)
            target_sources(${TEST_NAME} PRIVATE
                ${PROJECT_SOURCE_DIR}/src/llama-grammar.cpp
                ${PROJECT_SOURCE_DIR}/src/unicode.cpp
            )
            set_property(TEST ${TEST_NAME} APPEND PROPERTY LABELS "orchestration;model-free")
        endif()
        if (TEST_NAME STREQUAL "test-agent-code-projection")
            target_include_directories(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR}/tools/agent/code)
            target_sources(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR}/tools/agent/code/agent-lsp-projection.cpp)
            target_sources(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR}/tools/agent/code/agent-lsp-protocol.cpp)
        endif()
        if (TEST_NAME STREQUAL "test-agent-clangd-protocol")
            target_sources(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR}/tools/agent/code/agent-clangd-database.cpp)
            target_link_libraries(${TEST_NAME} PRIVATE llama-agent-code-syntax vendor::hash)
            target_include_directories(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR}/tools/agent/code)
            target_sources(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR}/tools/agent/code/agent-lsp-protocol.cpp)
            target_sources(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR}/tools/agent/code/agent-lsp-session.cpp)
            target_sources(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR}/tools/agent/code/agent-lsp-project.cpp)
            target_sources(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR}/tools/agent/code/agent-lsp-provider.cpp)
            target_sources(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR}/tools/agent/code/agent-lsp-projection.cpp)
            target_sources(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR}/tools/agent/host/agent-project-file-watch.cpp)
            if (MSVC)
                target_compile_options(${TEST_NAME} PRIVATE /UNDEBUG)
            else()
                target_compile_options(${TEST_NAME} PRIVATE -UNDEBUG)
            endif()
        endif()
        if (TEST_NAME STREQUAL "test-agent-project-sources")
            target_include_directories(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR})
            target_link_libraries(${TEST_NAME} PRIVATE llama-agent-runtime-support)
            set_property(TEST ${TEST_NAME} APPEND PROPERTY LABELS "agent;code-analysis;model-free")
        endif()
        if (TEST_NAME STREQUAL "test-agent-project-file-watch")
            target_include_directories(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR}/tools/agent/host)
            target_sources(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR}/tools/agent/host/agent-project-file-watch.cpp)
            set_property(TEST ${TEST_NAME} APPEND PROPERTY LABELS "agent;code-analysis;model-free")
        endif()
        if (TEST_NAME MATCHES "^test-agent-native-crash(-smoke|-cdb-smoke)?$")
            target_link_libraries(${TEST_NAME} PRIVATE vendor::hash)
        endif()
        if (TEST_NAME MATCHES "^test-agent-native-crash(-smoke)?$" AND LLAMA_AGENT_RUNTIME AND NOT ANDROID)
            target_link_libraries(${TEST_NAME} PRIVATE llama-agent-resource)
            target_compile_definitions(${TEST_NAME} PRIVATE LLAMA_NATIVE_CRASH_RESOURCE_TESTS=1)
        endif()
        if (TEST_NAME STREQUAL "test-agent-native-crash")
            target_include_directories(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR}/tools/agent/diagnostics ${PROJECT_SOURCE_DIR})
            target_sources(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR}/tools/agent/diagnostics/agent-native-crash.cpp)
        endif()
        if (TEST_NAME STREQUAL "test-agent-native-crash-smoke")
            target_include_directories(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR}/tools/agent/diagnostics ${PROJECT_SOURCE_DIR})
            target_sources(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR}/tools/agent/diagnostics/agent-native-crash.cpp)
            set_property(TEST ${TEST_NAME} PROPERTY SKIP_RETURN_CODE 77)
        endif()
        if (TEST_NAME STREQUAL "test-agent-native-crash-cdb-smoke")
            target_include_directories(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR}/tools/agent/diagnostics ${PROJECT_SOURCE_DIR})
            target_sources(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR}/tools/agent/diagnostics/agent-native-crash.cpp)
            set_property(TEST ${TEST_NAME} PROPERTY SKIP_RETURN_CODE 77)
        endif()
        if (TEST_NAME STREQUAL "test-agent-config-bootstrap")
            file(TO_CMAKE_PATH
                "${PROJECT_SOURCE_DIR}/scripts/agent-config-bootstrap.sh"
                AGENT_BOOTSTRAP_SCRIPT_PATH)
            target_compile_definitions(${TEST_NAME} PRIVATE
                LLAMA_AGENT_BOOTSTRAP_SCRIPT_PATH="${AGENT_BOOTSTRAP_SCRIPT_PATH}")
        endif()
        if (TEST_NAME STREQUAL "test-agent-learning-worker")
            target_sources(${TEST_NAME} PRIVATE
                ${PROJECT_SOURCE_DIR}/tools/agent/adaptation/agent-learning-worker.cpp)
            target_include_directories(${TEST_NAME} PRIVATE
                ${PROJECT_SOURCE_DIR}/tools/agent/adaptation)
            target_link_libraries(${TEST_NAME} PRIVATE llama-agent-core vendor::hash)
        endif()
        if (TEST_NAME STREQUAL "test-agent-learning-adapter-import")
            target_sources(${TEST_NAME} PRIVATE
                ${PROJECT_SOURCE_DIR}/tools/agent/adaptation/agent-learning-adapter-import.cpp)
            target_include_directories(${TEST_NAME} PRIVATE
                ${PROJECT_SOURCE_DIR}/tools/agent/adaptation)
            target_link_libraries(${TEST_NAME} PRIVATE vendor::hash)
        endif()
        if (TEST_NAME STREQUAL "test-agent-synthetic-tool-cases")
            target_link_libraries(${TEST_NAME} PRIVATE llama-agent-tooling)
            target_include_directories(${TEST_NAME} PRIVATE ${PROJECT_SOURCE_DIR})
        endif()
        set_property(TEST ${TEST_NAME} PROPERTY LABELS agent)
        if (TEST_NAME STREQUAL "test-agent-resource-catalog-cozo")
            set_property(TEST ${TEST_NAME} APPEND PROPERTY LABELS "resources;model-free")
        endif()
        if (TEST_NAME STREQUAL "test-agent-daemon-tool-events")
            set_property(TEST ${TEST_NAME} APPEND PROPERTY LABELS "model-free")
        endif()
        if (TEST_NAME STREQUAL "test-agent-dsl-grammar")
            target_compile_definitions(${TEST_NAME} PRIVATE NDEBUG)
            set_property(TEST ${TEST_NAME} APPEND PROPERTY LABELS "orchestration;model-free")
        endif()
        if (TEST_NAME STREQUAL "test-agent-code-projection")
            set_property(TEST ${TEST_NAME} APPEND PROPERTY LABELS "code;model-free")
        endif()
        if (TEST_NAME STREQUAL "test-agent-chat-routing")
            set_property(TEST ${TEST_NAME} APPEND PROPERTY LABELS "orchestration;investigation")
        endif()
        if (TEST_NAME MATCHES "^(test-agent-chat-routing|test-agent-prepared-generation|test-tool-family-index)$")
            set_property(TEST ${TEST_NAME} APPEND PROPERTY LABELS model-free)
        endif()
    endforeach()

    add_executable(test-agent-flydelta-recirculation-memory test-agent-flydelta-recirculation-memory.cpp)
    target_link_libraries(test-agent-flydelta-recirculation-memory PRIVATE llama-agent-flydelta)
    add_test(NAME test-agent-flydelta-recirculation-memory COMMAND test-agent-flydelta-recirculation-memory)
    set_property(TEST test-agent-flydelta-recirculation-memory PROPERTY LABELS "agent;flydelta;recirculation;model-free")

    add_executable(test-agent-template-library-store test-agent-template-library-store.cpp)
    target_include_directories(test-agent-template-library-store PRIVATE ${PROJECT_SOURCE_DIR})
    target_link_libraries(test-agent-template-library-store PRIVATE llama-agent-daemon-library llama-agent-core)
    target_compile_features(test-agent-template-library-store PRIVATE cxx_std_17)
    target_compile_definitions(test-agent-template-library-store PRIVATE NDEBUG)
    add_test(NAME test-agent-template-library-store COMMAND test-agent-template-library-store)
    set_tests_properties(test-agent-template-library-store PROPERTIES LABELS "agent;model-free;template-library")

    add_executable(test-agent-template-library test-agent-template-library.cpp)
    target_link_libraries(test-agent-template-library PRIVATE llama-agent-core llama-agent-runtime-support)
    target_include_directories(test-agent-template-library PRIVATE ${PROJECT_SOURCE_DIR})
    target_compile_features(test-agent-template-library PRIVATE cxx_std_17)
    target_compile_definitions(test-agent-template-library PRIVATE NDEBUG)
    add_test(NAME test-agent-template-library COMMAND test-agent-template-library)
    set_tests_properties(test-agent-template-library PROPERTIES LABELS "agent;model-free;template-library")

    add_executable(test-agent-flexible-workflow test-agent-flexible-workflow.cpp)
    target_include_directories(test-agent-flexible-workflow PRIVATE ${PROJECT_SOURCE_DIR})
    target_link_libraries(test-agent-flexible-workflow PRIVATE llama-agent-core llama-agent-runtime-support)
    target_compile_features(test-agent-flexible-workflow PRIVATE cxx_std_17)
    target_compile_definitions(test-agent-flexible-workflow PRIVATE NDEBUG LLAMA_AGENT_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
    foreach(CONTRACT formats dataset-handles continuation blueprint package)
        add_test(NAME test-agent-flexible-workflow-${CONTRACT}
            COMMAND test-agent-flexible-workflow ${CONTRACT})
        set_tests_properties(test-agent-flexible-workflow-${CONTRACT} PROPERTIES
            LABELS "agent;investigation;orchestration;model-free" TIMEOUT 30)
    endforeach()

    add_executable(test-agent-planner-orchestration test-agent-planner-orchestration.cpp)
    target_include_directories(test-agent-planner-orchestration PRIVATE ${PROJECT_SOURCE_DIR})
    target_link_libraries(test-agent-planner-orchestration PRIVATE
        llama-agent-core llama-agent-runtime-support)
    target_compile_features(test-agent-planner-orchestration PRIVATE cxx_std_17)
    # Exercise the contracts with release assertions disabled as in production.
    target_compile_definitions(test-agent-planner-orchestration PRIVATE NDEBUG)
    foreach(CONTRACT rejection recovery dispatch interruptions blueprint review)
        add_test(NAME test-agent-planner-${CONTRACT}
            COMMAND test-agent-planner-orchestration ${CONTRACT})
        set_tests_properties(test-agent-planner-${CONTRACT} PROPERTIES
            LABELS "agent;orchestration;model-free" TIMEOUT 30)
    endforeach()

    llama_build_and_test(test-agent-semi-oracle-teaching.cpp)
    target_link_libraries(test-agent-semi-oracle-teaching PRIVATE
        llama-agent-core llama-agent-flydelta)
    target_include_directories(test-agent-semi-oracle-teaching PRIVATE
        ${PROJECT_SOURCE_DIR})
    set_property(TEST test-agent-semi-oracle-teaching PROPERTY LABELS agent-adaptation)

    llama_build_and_test(test-agent-semi-oracle-tool-adapter.cpp)
    target_link_libraries(test-agent-semi-oracle-tool-adapter PRIVATE
        llama-agent-core llama-agent-tooling)
    target_include_directories(test-agent-semi-oracle-tool-adapter PRIVATE
        ${PROJECT_SOURCE_DIR})
    set_property(TEST test-agent-semi-oracle-tool-adapter PROPERTY LABELS agent)

    if (LLAMA_MEMORY_COZO)
        llama_build_and_test(test-agent-semi-oracle-cozo.cpp)
        target_link_libraries(test-agent-semi-oracle-cozo PRIVATE
            llama-agent-core llama-agent-adaptation-storage)
        target_include_directories(test-agent-semi-oracle-cozo PRIVATE
            ${PROJECT_SOURCE_DIR}/tools/agent/adaptation)
        set_property(TEST test-agent-semi-oracle-cozo PROPERTY LABELS agent-adaptation)
    endif()

    llama_test_cmd(
        ${Python3_EXECUTABLE}
        NAME test-agent-provider-bootstrap
        LABEL agent
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        ARGS ${PROJECT_SOURCE_DIR}/tests/test-agent-provider-bootstrap.py ${PROJECT_SOURCE_DIR}
    )

    llama_build_and_test(test-agent-learning-transaction-backends.cpp)
    target_link_libraries(test-agent-learning-transaction-backends PRIVATE
        llama-agent-core llama-agent-adaptation-storage)
    target_include_directories(test-agent-learning-transaction-backends PRIVATE
        ${PROJECT_SOURCE_DIR}/tools/agent/adaptation)
    if (LLAMA_MEMORY_COZO)
        target_compile_definitions(test-agent-learning-transaction-backends PRIVATE
            LLAMA_AGENT_ADAPTATION_TEST_COZO)
    endif()
    if (LLAMA_AGENT_STORAGE_SQLITE)
        target_compile_definitions(test-agent-learning-transaction-backends PRIVATE
            LLAMA_AGENT_ADAPTATION_TEST_SQLITE)
    endif()

    if (LLAMA_MEMORY_COZO)
        llama_build_and_test(test-agent-flydelta-teaching-material-cozo.cpp)
        llama_link_cozo(test-agent-flydelta-teaching-material-cozo)
        target_link_libraries(test-agent-flydelta-teaching-material-cozo PRIVATE
            llama-agent-core llama-agent-adaptation-storage)
        target_include_directories(test-agent-flydelta-teaching-material-cozo PRIVATE
            ${PROJECT_SOURCE_DIR}/tools/agent/adaptation)
        target_compile_definitions(test-agent-flydelta-teaching-material-cozo PRIVATE
            LLAMA_AGENT_ADAPTATION_TEST_COZO)
        set_property(TEST test-agent-flydelta-teaching-material-cozo PROPERTY LABELS agent-adaptation)
        llama_build_and_test(test-agent-flydelta-positive-integration.cpp)
        target_include_directories(test-agent-flydelta-positive-integration PRIVATE ${PROJECT_SOURCE_DIR})
        target_link_libraries(test-agent-flydelta-positive-integration PRIVATE
            llama-agent-core llama-agent-daemon-library llama-agent-adaptation-storage llama-agent-flydelta)
        set_property(TEST test-agent-flydelta-positive-integration PROPERTY LABELS "agent;flydelta;model-free;integration;recovery")
    endif()
    set_property(TEST test-agent-learning-transaction-backends PROPERTY LABELS agent)

    # This contract intentionally has no llama/CLI dependency.  Keeping it as
    # a header-only CTest makes the host-neutral boundary compile-testable on
    # Android and desktop without relinking the full agent runtime.
    add_executable(test-agent-runtime-contract test-agent-runtime-contract.cpp)
    target_include_directories(test-agent-runtime-contract PRIVATE
        ${PROJECT_SOURCE_DIR}
        ${PROJECT_SOURCE_DIR}/common
        ${PROJECT_SOURCE_DIR}/vendor
        ${PROJECT_SOURCE_DIR}/include
        ${PROJECT_SOURCE_DIR}/ggml/include)
    target_compile_features(test-agent-runtime-contract PRIVATE cxx_std_17)
    add_test(NAME test-agent-runtime-contract COMMAND test-agent-runtime-contract)
    set_property(TEST test-agent-runtime-contract PROPERTY LABELS agent)

    add_executable(test-agent-investigation-contract test-agent-investigation-contract.cpp)
    target_link_libraries(test-agent-investigation-contract PRIVATE llama-agent-core)
    add_test(NAME test-agent-investigation-contract COMMAND test-agent-investigation-contract)
    set_property(TEST test-agent-investigation-contract PROPERTY LABELS "agent;investigation;model-free")

    add_executable(test-agent-visualization-contract test-agent-visualization-contract.cpp)
    target_compile_definitions(test-agent-visualization-contract PRIVATE LLAMA_AGENT_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
    target_link_libraries(test-agent-visualization-contract PRIVATE llama-agent-core)
    add_test(NAME test-agent-visualization-contract COMMAND test-agent-visualization-contract)
    set_property(TEST test-agent-visualization-contract PROPERTY LABELS "agent;visualization;model-free")

    add_executable(test-agent-visualization-tool test-agent-visualization-tool.cpp)
    target_link_libraries(test-agent-visualization-tool PRIVATE llama-agent-core llama-agent-tool-provider vendor::hash)
    add_test(NAME test-agent-visualization-tool COMMAND test-agent-visualization-tool)
    set_property(TEST test-agent-visualization-tool PROPERTY LABELS "agent;visualization;model-free")

    add_executable(test-agent-event-queue test-agent-event-queue.cpp)
    target_include_directories(test-agent-event-queue PRIVATE
        ${PROJECT_SOURCE_DIR}
        ${PROJECT_SOURCE_DIR}/common
        ${PROJECT_SOURCE_DIR}/vendor
        ${PROJECT_SOURCE_DIR}/include
        ${PROJECT_SOURCE_DIR}/ggml/include)
    target_compile_features(test-agent-event-queue PRIVATE cxx_std_17)
    add_test(NAME test-agent-event-queue COMMAND test-agent-event-queue)
    set_property(TEST test-agent-event-queue PROPERTY LABELS agent)

    # Optional web tests use already installed dependencies; configuring C++
    # never installs Node packages or builds a frontend as a side effect.
    find_program(LLAMA_AGENT_WEB_TEST_NODE_EXECUTABLE NAMES node)
    set(LLAMA_AGENT_WEB_TEST_DIR "${PROJECT_SOURCE_DIR}/examples/llama-agent.web")
    if (LLAMA_AGENT_WEB_TEST_NODE_EXECUTABLE AND EXISTS "${LLAMA_AGENT_WEB_TEST_DIR}/node_modules/vitest/vitest.mjs")
        add_test(NAME test-agent-web-workspace
            COMMAND "${LLAMA_AGENT_WEB_TEST_NODE_EXECUTABLE}"
                "${LLAMA_AGENT_WEB_TEST_DIR}/node_modules/vitest/vitest.mjs" run)
        set_tests_properties(test-agent-web-workspace PROPERTIES
            WORKING_DIRECTORY "${LLAMA_AGENT_WEB_TEST_DIR}" LABELS "agent;web;model-free")
    endif()

    if (LLAMA_MEMORY_COZO)
        llama_build_and_test(test-agent-data-store-cozo.cpp)
        target_link_libraries(test-agent-data-store-cozo PRIVATE llama-agent-storage-cozo)
        target_include_directories(test-agent-data-store-cozo PRIVATE ${PROJECT_SOURCE_DIR}/tools/agent/data)
        llama_link_cozo(test-agent-data-store-cozo)
        set_property(TEST test-agent-data-store-cozo PROPERTY LABELS agent)

        add_executable(llama-agent-data-store-cozo-seed
            agent-data-store-cozo-seed.cpp)
        target_link_libraries(llama-agent-data-store-cozo-seed PRIVATE llama-agent-storage-cozo)
        target_include_directories(llama-agent-data-store-cozo-seed PRIVATE ${PROJECT_SOURCE_DIR}/tools/agent/data)
        target_compile_features(llama-agent-data-store-cozo-seed PRIVATE cxx_std_17)
    endif()
endif()

if (LLAMA_AGENT_RUNTIME)
    add_executable(test-agent-mcp-dual-era test-agent-mcp-dual-era.cpp)
    target_link_libraries(test-agent-mcp-dual-era PRIVATE llama-agent-mcp-server llama-agent-tool-provider cpp-httplib)
    target_compile_options(test-agent-mcp-dual-era PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/UNDEBUG> $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-UNDEBUG>)
    add_test(NAME test-agent-mcp-dual-era COMMAND test-agent-mcp-dual-era)
    set_tests_properties(test-agent-mcp-dual-era PROPERTIES LABELS "agent;model-free;mcp" TIMEOUT 60)
endif()

if (LLAMA_AGENT_RUNTIME)
    add_executable(test-agent-mcp-skills test-agent-mcp-skills.cpp)
    target_link_libraries(test-agent-mcp-skills PRIVATE llama-agent-daemon-library llama-agent-mcp-server llama-agent-core vendor::hash)
    if (LLAMA_MEMORY_COZO AND LLAMA_PLAN_COZO)
        target_compile_definitions(test-agent-mcp-skills PRIVATE LLAMA_MEMORY_USE_COZO LLAMA_PLAN_USE_COZO)
        target_link_libraries(test-agent-mcp-skills PRIVATE llama-agent-storage-cozo)
    endif()
    add_test(NAME test-agent-mcp-skills COMMAND test-agent-mcp-skills)
    set_tests_properties(test-agent-mcp-skills PROPERTIES LABELS "agent;model-free;mcp;template-library" TIMEOUT 120)
endif()

if (LLAMA_AGENT_RUNTIME AND LLAMA_MEMORY_COZO AND LLAMA_PLAN_COZO)
    add_test(NAME llama-agent-mcp-skills-transport-smoke
        COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/scripts/agent-mcp-skills-smoke.py
            ${CMAKE_BINARY_DIR} --binary-dir $<TARGET_FILE_DIR:llama-agent-mcp-stdio-server> --output ${CMAKE_BINARY_DIR}/mcp-skills-smoke)
    set_tests_properties(llama-agent-mcp-skills-transport-smoke PROPERTIES LABELS "agent;model-free;mcp;smoke" TIMEOUT 180 RUN_SERIAL TRUE)
endif()

if (LLAMA_AGENT_RUNTIME)
    add_executable(test-agent-mcp-tasks test-agent-mcp-tasks.cpp)
    target_link_libraries(test-agent-mcp-tasks PRIVATE llama-agent-mcp-server llama-agent-tool-provider)
    if (LLAMA_MEMORY_COZO)
        target_compile_definitions(test-agent-mcp-tasks PRIVATE LLAMA_MEMORY_USE_COZO)
        target_link_libraries(test-agent-mcp-tasks PRIVATE llama-agent-storage-cozo)
    endif()
    add_test(NAME test-agent-mcp-tasks COMMAND test-agent-mcp-tasks)
    set_tests_properties(test-agent-mcp-tasks PROPERTIES LABELS "agent;model-free;mcp" TIMEOUT 120)
endif()

if (LLAMA_AGENT_RUNTIME AND LLAMA_MEMORY_COZO AND LLAMA_PLAN_COZO)
    add_test(NAME llama-agent-mcp-tasks-transport-smoke
        COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/scripts/agent-mcp-tasks-smoke.py
            ${CMAKE_BINARY_DIR} --binary-dir $<TARGET_FILE_DIR:llama-agent-mcp-stdio-server> --output ${CMAKE_BINARY_DIR}/mcp-tasks-smoke)
    set_tests_properties(llama-agent-mcp-tasks-transport-smoke PROPERTIES LABELS "agent;model-free;mcp;smoke" TIMEOUT 180 RUN_SERIAL TRUE)
endif()

if (LLAMA_AGENT_RUNTIME)
    add_executable(test-agent-mcp-modern test-agent-mcp-modern.cpp)
    target_link_libraries(test-agent-mcp-modern PRIVATE llama-agent-mcp-server llama-agent-mcp-core)
    add_test(NAME test-agent-mcp-modern COMMAND test-agent-mcp-modern)
    set_tests_properties(test-agent-mcp-modern PROPERTIES LABELS "agent;model-free;mcp" TIMEOUT 120)
endif()

if (LLAMA_AGENT_RUNTIME)
    add_executable(test-agent-mcp-peer test-agent-mcp-peer.cpp)
    target_link_libraries(test-agent-mcp-peer PRIVATE llama-agent-mcp-client-library)
    add_test(NAME test-agent-mcp-peer COMMAND test-agent-mcp-peer)
    set_tests_properties(test-agent-mcp-peer PROPERTIES LABELS "agent;model-free;mcp" TIMEOUT 120)
endif()

if (LLAMA_AGENT_RUNTIME)
    add_executable(test-agent-mcp-peer-transport test-agent-mcp-peer-transport.cpp)
    target_link_libraries(test-agent-mcp-peer-transport PRIVATE llama-agent-mcp-client-library cpp-httplib)
    add_dependencies(test-agent-mcp-peer-transport llama-agent-mcp-stdio-server)
    add_test(NAME test-agent-mcp-peer-transport COMMAND test-agent-mcp-peer-transport $<TARGET_FILE:llama-agent-mcp-stdio-server>)
    set_tests_properties(test-agent-mcp-peer-transport PROPERTIES LABELS "agent;model-free;mcp;smoke" TIMEOUT 120)
endif()

if (TARGET llama-agent-core)
    add_executable(test-agent-interaction test-agent-interaction.cpp)
    target_link_libraries(test-agent-interaction PRIVATE llama-agent-core)
    add_test(NAME test-agent-interaction COMMAND test-agent-interaction)
    set_tests_properties(test-agent-interaction PROPERTIES LABELS "agent;model-free;mcp" TIMEOUT 120)
endif()

if (LLAMA_AGENT_RUNTIME)
    add_executable(test-agent-mcp-interaction-transport test-agent-mcp-interaction-transport.cpp)
    target_link_libraries(test-agent-mcp-interaction-transport PRIVATE llama-agent-mcp-client-library llama-agent-mcp-server cpp-httplib)
    add_dependencies(test-agent-mcp-interaction-transport llama-agent-mcp-stdio-server)
    add_test(NAME test-agent-mcp-interaction-transport COMMAND test-agent-mcp-interaction-transport $<TARGET_FILE:llama-agent-mcp-stdio-server>)
    set_tests_properties(test-agent-mcp-interaction-transport PROPERTIES LABELS "agent;model-free;mcp;smoke" TIMEOUT 120)
endif()

if (LLAMA_AGENT_RUNTIME)
    add_executable(test-agent-mcp-subscription test-agent-mcp-subscription.cpp)
    target_link_libraries(test-agent-mcp-subscription PRIVATE llama-agent-mcp-client-library llama-agent-mcp-server)
    add_test(NAME test-agent-mcp-subscription COMMAND test-agent-mcp-subscription)
    set_tests_properties(test-agent-mcp-subscription PROPERTIES LABELS "agent;model-free;mcp" TIMEOUT 120)
endif()

if (LLAMA_AGENT_RUNTIME)
    add_executable(test-agent-code-provider-seams test-agent-code-provider-seams.cpp)
    target_include_directories(test-agent-code-provider-seams PRIVATE ${PROJECT_SOURCE_DIR})
    target_link_libraries(test-agent-code-provider-seams PRIVATE llama-agent-code llama-agent-runtime-support)
    if (LLAMA_AGENT_TOOLS_CLANG)
        target_compile_definitions(test-agent-code-provider-seams PRIVATE EXPECT_CLANG_BACKEND=1)
    endif()
    # Compile the actual host seam without Clang's feature macro. The shared
    # LSP library has no Clang enablement requirement; no runtime host is linked.
    add_executable(test-agent-code-provider-seams-no-clang test-agent-code-provider-seams.cpp
        ${PROJECT_SOURCE_DIR}/tools/agent/host/agent-code-provider-bindings.cpp)
    target_include_directories(test-agent-code-provider-seams-no-clang PRIVATE ${PROJECT_SOURCE_DIR})
    target_link_libraries(test-agent-code-provider-seams-no-clang PRIVATE llama-agent-code)
    add_test(NAME test-agent-code-provider-seams-no-clang COMMAND test-agent-code-provider-seams-no-clang)
    set_tests_properties(test-agent-code-provider-seams-no-clang PROPERTIES LABELS "agent;code-analysis;model-free" TIMEOUT 30)
    add_test(NAME test-agent-code-provider-seams COMMAND test-agent-code-provider-seams)
    set_tests_properties(test-agent-code-provider-seams PROPERTIES LABELS "agent;code-analysis;model-free" TIMEOUT 30)
endif()

if (LLAMA_AGENT_RUNTIME)
    add_executable(test-agent-assignment-operation test-agent-assignment-operation.cpp)
    target_include_directories(test-agent-assignment-operation PRIVATE ${PROJECT_SOURCE_DIR})
    target_link_libraries(test-agent-assignment-operation PRIVATE llama-agent-daemon-library)
    add_test(NAME test-agent-assignment-operation COMMAND test-agent-assignment-operation)
    set_tests_properties(test-agent-assignment-operation PROPERTIES LABELS "agent;model-free;interaction" TIMEOUT 30)
endif()

if (LLAMA_AGENT_RUNTIME)
    add_executable(test-agent-language-smoke test-agent-language-smoke.cpp)
    target_include_directories(test-agent-language-smoke PRIVATE ${PROJECT_SOURCE_DIR})
    target_link_libraries(test-agent-language-smoke PRIVATE llama-agent-code)
    find_program(LLAMA_TEST_RUST_ANALYZER NAMES rust-analyzer)
    # rustup can provide a shim even when the analyzer component is absent.
    if (LLAMA_TEST_RUST_ANALYZER)
        execute_process(COMMAND ${LLAMA_TEST_RUST_ANALYZER} --version
            RESULT_VARIABLE AGENT_RUST_ANALYZER_STATUS
            OUTPUT_QUIET ERROR_QUIET TIMEOUT 20)
        if (NOT AGENT_RUST_ANALYZER_STATUS STREQUAL "0")
            set(LLAMA_TEST_RUST_ANALYZER "")
        endif()
    endif()
    find_program(LLAMA_TEST_CSHARP_LS NAMES csharp-ls)
    foreach(language rust-analyzer csharp-ls)
        if(language STREQUAL "rust-analyzer")
            set(server "${LLAMA_TEST_RUST_ANALYZER}")
        else()
            set(server "${LLAMA_TEST_CSHARP_LS}")
        endif()
        if(server)
            add_test(NAME test-agent-${language}-smoke COMMAND test-agent-language-smoke ${language} ${server})
        else()
            add_test(NAME test-agent-${language}-smoke COMMAND test-agent-language-smoke)
        endif()
        set_tests_properties(test-agent-${language}-smoke PROPERTIES LABELS "agent;code-analysis;model-free;smoke" TIMEOUT 120 SKIP_RETURN_CODE 77)
    endforeach()
    add_executable(test-agent-clangd-reference-smoke test-agent-clangd-reference-smoke.cpp)
    target_include_directories(test-agent-clangd-reference-smoke PRIVATE ${PROJECT_SOURCE_DIR})
    target_link_libraries(test-agent-clangd-reference-smoke PRIVATE llama-agent-code llama-agent-runtime-support)
    find_program(LLAMA_TEST_CLANGD_EXECUTABLE NAMES clangd)
    if (LLAMA_TEST_CLANGD_EXECUTABLE)
        add_test(NAME test-agent-clangd-reference-smoke COMMAND test-agent-clangd-reference-smoke ${LLAMA_TEST_CLANGD_EXECUTABLE})
    else()
        add_test(NAME test-agent-clangd-reference-smoke COMMAND test-agent-clangd-reference-smoke)
    endif()
    set_tests_properties(test-agent-clangd-reference-smoke PROPERTIES LABELS "agent;code-analysis;model-free;smoke" TIMEOUT 90 SKIP_RETURN_CODE 77)
endif()

if (LLAMA_AGENT_RUNTIME AND LLAMA_MEMORY_COZO AND LLAMA_PLAN_COZO)
    add_test(NAME llama-agent-context-resolve-transport-smoke
        COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/scripts/agent-context-resolve-smoke.py
            ${CMAKE_BINARY_DIR} --binary-dir $<TARGET_FILE_DIR:llama-agent-mcp-stdio-server> --output ${CMAKE_BINARY_DIR}/context-resolve-smoke)
    set_tests_properties(llama-agent-context-resolve-transport-smoke PROPERTIES LABELS "agent;model-free;mcp;context;smoke" TIMEOUT 90 RUN_SERIAL TRUE)
endif()

if (LLAMA_AGENT_RUNTIME AND LLAMA_MEMORY_COZO AND LLAMA_PLAN_COZO)
    add_test(NAME llama-agent-code-evidence-transport-smoke
        COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/scripts/agent-code-evidence-smoke.py
            ${CMAKE_BINARY_DIR} --binary-dir $<TARGET_FILE_DIR:llama-agent-mcp-stdio-server> --output ${CMAKE_BINARY_DIR}/code-evidence-smoke)
    set_tests_properties(llama-agent-code-evidence-transport-smoke PROPERTIES LABELS "agent;model-free;mcp;code-analysis;smoke" TIMEOUT 180 RUN_SERIAL TRUE SKIP_RETURN_CODE 77)
endif()

if (LLAMA_AGENT_RUNTIME)
    add_test(NAME test-agent-web-interactions
        COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/scripts/agent-web-interactions-smoke.py
            --web $<TARGET_FILE:llama-agent-web>)
    set_tests_properties(test-agent-web-interactions PROPERTIES LABELS "agent;web;model-free;smoke" TIMEOUT 30)
    if (LLAMA_MEMORY_COZO AND LLAMA_PLAN_COZO)
        add_test(NAME test-agent-web-review-chain
            COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/scripts/agent-web-review-chain-smoke.py
                --daemon $<TARGET_FILE:llama-agent-daemon> --web $<TARGET_FILE:llama-agent-web>)
        add_test(NAME test-agent-web-review-group
            COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/scripts/agent-web-review-chain-smoke.py
                --daemon $<TARGET_FILE:llama-agent-daemon> --web $<TARGET_FILE:llama-agent-web> --group)
        set_tests_properties(test-agent-web-review-group PROPERTIES LABELS "agent;web;model-free;smoke;interaction" TIMEOUT 240)
        set_tests_properties(test-agent-web-review-chain PROPERTIES LABELS "agent;web;model-free;smoke;interaction" TIMEOUT 240)
    endif()
endif()

if (Python3_EXECUTABLE)
    add_test(NAME test-agent-development-evidence
        COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/scripts/agent-development-evidence-smoke.py)
    set_tests_properties(test-agent-development-evidence PROPERTIES
        LABELS "agent;diagnostics;functional" TIMEOUT 90 SKIP_RETURN_CODE 77)
    foreach(lifecycle_system cmake cargo dotnet)
        add_test(NAME test-agent-development-lifecycle-${lifecycle_system}
            COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/scripts/agent-development-lifecycle-smoke.py --system ${lifecycle_system})
        set_tests_properties(test-agent-development-lifecycle-${lifecycle_system} PROPERTIES
            LABELS "agent;development;smoke;model-free" TIMEOUT 420 SKIP_RETURN_CODE 77)
    endforeach()
endif()

if (LLAMA_AGENT_SANDBOX AND LLAMA_AGENT_RUNTIME AND NOT ANDROID AND Python3_EXECUTABLE AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_executable(test-agent-dap test-agent-dap.cpp)
    target_link_libraries(test-agent-dap PRIVATE llama-agent-runtime-support)
    target_include_directories(test-agent-dap PRIVATE ${PROJECT_SOURCE_DIR})
    target_compile_options(test-agent-dap PRIVATE -UNDEBUG)
    add_test(NAME test-agent-dap COMMAND test-agent-dap ${PROJECT_SOURCE_DIR}/scripts/agent-dap-fixture.py)
    set_tests_properties(test-agent-dap PROPERTIES LABELS "agent;debug;model-free" TIMEOUT 90)
endif()

if (LLAMA_AGENT_RUNTIME)
    add_executable(test-file-record-source test-file-record-source.cpp)
    target_link_libraries(test-file-record-source PRIVATE llama-agent-domain-contracts)
    target_compile_features(test-file-record-source PRIVATE cxx_std_17)
    add_test(NAME test-file-record-source COMMAND test-file-record-source)
    set_tests_properties(test-file-record-source PROPERTIES LABELS "agent;orchestration;model-free" TIMEOUT 30)
endif()
if (LLAMA_AGENT_RUNTIME)
    add_executable(test-file-record-tools test-file-record-tools.cpp)
    target_include_directories(test-file-record-tools PRIVATE ${PROJECT_SOURCE_DIR})
    target_link_libraries(test-file-record-tools PRIVATE llama-agent-runtime-support llama-agent-resource llama-agent-data)
    add_test(NAME test-file-record-tools COMMAND test-file-record-tools)
    set_tests_properties(test-file-record-tools PROPERTIES LABELS "agent;orchestration;model-free" TIMEOUT 60)
endif()

if (LLAMA_AGENT_RUNTIME AND Python3_EXECUTABLE AND NOT ANDROID AND NOT CMAKE_CROSSCOMPILING)
    set(FILE_RECORD_TEST_BACKENDS)
    if (LLAMA_MEMORY_COZO)
        list(APPEND FILE_RECORD_TEST_BACKENDS cozo)
    endif()
    if (LLAMA_AGENT_STORAGE_SQLITE)
        list(APPEND FILE_RECORD_TEST_BACKENDS sqlite)
    endif()
    foreach(FILE_RECORD_BACKEND IN LISTS FILE_RECORD_TEST_BACKENDS)
        add_test(NAME test-file-record-mcp-${FILE_RECORD_BACKEND}
            COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/scripts/agent-file-record-mcp-smoke.py
                $<TARGET_FILE:llama-agent-mcp-stdio-server> --backend ${FILE_RECORD_BACKEND}
                --output ${CMAKE_BINARY_DIR}/file-record-mcp-${FILE_RECORD_BACKEND})
        set_tests_properties(test-file-record-mcp-${FILE_RECORD_BACKEND} PROPERTIES
            LABELS "agent;orchestration;model-free;mcp;smoke" TIMEOUT 90)
    endforeach()
endif()

if (LLAMA_AGENT_RUNTIME AND LLAMA_MEMORY_COZO AND Python3_EXECUTABLE AND NOT ANDROID AND NOT CMAKE_CROSSCOMPILING)
    add_test(NAME test-file-record-mcp-codex-profile
        COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/scripts/agent-file-record-mcp-smoke.py
            $<TARGET_FILE:llama-agent-mcp-stdio-server> --backend cozo
            --config ${PROJECT_SOURCE_DIR}/docs/examples/agent-host-config-codex-mcp-tools.json
            --output ${CMAKE_BINARY_DIR}/file-record-mcp-codex-profile)
    set_tests_properties(test-file-record-mcp-codex-profile PROPERTIES
        LABELS "agent;orchestration;model-free;mcp;smoke;codex" TIMEOUT 90)
endif()

if (LLAMA_AGENT_RUNTIME)
    add_executable(test-agent-skill-tools test-agent-skill-tools.cpp)
    target_include_directories(test-agent-skill-tools PRIVATE ${PROJECT_SOURCE_DIR})
    target_link_libraries(test-agent-skill-tools PRIVATE llama-agent-runtime-support vendor::hash)
    add_test(NAME test-agent-skill-tools COMMAND test-agent-skill-tools)
    set_tests_properties(test-agent-skill-tools PROPERTIES LABELS "agent;model-free;skills" TIMEOUT 60)
    add_executable(test-agent-skill-directory test-agent-skill-directory.cpp)
    target_include_directories(test-agent-skill-directory PRIVATE ${PROJECT_SOURCE_DIR})
    target_link_libraries(test-agent-skill-directory PRIVATE llama-agent-runtime-support)
    add_test(NAME test-agent-skill-directory COMMAND test-agent-skill-directory)
    set_tests_properties(test-agent-skill-directory PROPERTIES LABELS "agent;model-free;skills" TIMEOUT 120)
    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND)
        set_tests_properties(test-agent-skill-directory PROPERTIES ENVIRONMENT
            "LLAMA_AGENT_SKILLS_PYTHON=${Python3_EXECUTABLE};LLAMA_AGENT_SKILLS_CONVERTER=${PROJECT_SOURCE_DIR}/scripts/agent-skills-convert.py")
        add_test(NAME test-agent-skills-converter COMMAND ${Python3_EXECUTABLE}
            ${PROJECT_SOURCE_DIR}/scripts/test-agent-skills-convert.py)
        set_tests_properties(test-agent-skills-converter PROPERTIES LABELS "agent;model-free;skills" TIMEOUT 60)
    endif()
    add_executable(test-agent-skill-package test-agent-skill-package.cpp)
    target_link_libraries(test-agent-skill-package PRIVATE llama-agent-core)
    add_test(NAME test-agent-skill-package COMMAND test-agent-skill-package)
    set_tests_properties(test-agent-skill-package PROPERTIES LABELS "agent;model-free;skills" TIMEOUT 60)
    add_executable(test-agent-mcp-method-selection test-agent-mcp-method-selection.cpp)
    target_include_directories(test-agent-mcp-method-selection PRIVATE ${PROJECT_SOURCE_DIR})
    target_link_libraries(test-agent-mcp-method-selection PRIVATE llama-agent-daemon-library llama-agent-runtime-support)
    add_test(NAME test-agent-mcp-method-selection COMMAND test-agent-mcp-method-selection)
    set_tests_properties(test-agent-mcp-method-selection PROPERTIES LABELS "agent;model-free;mcp" TIMEOUT 60)
endif()
