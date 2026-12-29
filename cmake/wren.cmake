set(KESTREL_WREN_DIR "" CACHE PATH "Local wren-rv32 checkout (empty: fetch from GitHub)")
set(KESTREL_WREN_TAG "main" CACHE STRING "quaslir/wren-rv32 branch or tag to fetch")

if(KESTREL_WREN_DIR)
    set(KESTREL_WREN_SOURCE "${KESTREL_WREN_DIR}")
else()
    include(FetchContent)
    FetchContent_Declare(wren_rv32
        GIT_REPOSITORY https://github.com/quaslir/wren-rv32.git
        GIT_TAG        ${KESTREL_WREN_TAG}
        GIT_SHALLOW    TRUE
        GIT_PROGRESS   TRUE
        SOURCE_SUBDIR  do-not-build
    )
    FetchContent_MakeAvailable(wren_rv32)
    set(KESTREL_WREN_SOURCE "${wren_rv32_SOURCE_DIR}")
endif()

if(EXISTS "${KESTREL_WREN_SOURCE}/sw/include/wren.h")
    set(KESTREL_WREN_INCLUDE "${KESTREL_WREN_SOURCE}/sw/include")
elseif(EXISTS "${KESTREL_WREN_SOURCE}/sw/wren.h")
    set(KESTREL_WREN_INCLUDE "${KESTREL_WREN_SOURCE}/sw")
else()
    message(FATAL_ERROR "wren.h not found in ${KESTREL_WREN_SOURCE}/sw/include or ${KESTREL_WREN_SOURCE}/sw (set KESTREL_WREN_DIR)")
endif()

add_library(wren INTERFACE)
target_include_directories(wren INTERFACE "${KESTREL_WREN_INCLUDE}")
