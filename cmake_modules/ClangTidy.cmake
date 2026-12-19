find_program(CLANG_TIDY_EXE "clang-tidy")
if (CLANG_TIDY_EXE)
    set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
    file(GLOB_RECURSE ALL_SOURCE_FILES *.cpp)
    list(FILTER ALL_SOURCE_FILES EXCLUDE REGEX "^${CMAKE_BINARY_DIR}")

    add_custom_target(lint
        COMMAND ${CLANG_TIDY_EXE} -quiet
            --config-file=${CMAKE_SOURCE_DIR}/.clang-tidy
            -p ${CMAKE_BINARY_DIR}
            ${ALL_SOURCE_FILES}
        COMMENT "Linting files using clang-tidy..."
        USES_TERMINAL
    )
endif()
