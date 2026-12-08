file(GLOB NOFRENDO_SRC
    "nofrendo/*.c"
    "nofrendo/nes/*.c"
    "nofrendo/mappers/map*.c"
)

idf_component_register(
    SRCS
        "src/emu.c"
        "src/emu_stub.c"
        "src/emu_nofrendo.c"
        ${NOFRENDO_SRC}
    INCLUDE_DIRS "include" "nofrendo"
    REQUIRES
        heap
        log
)

target_compile_options(${COMPONENT_LIB} PRIVATE
    -O3
    -Wno-array-bounds
    -Wno-error=format
    -Wno-format
    -Wno-unused-function
    -Wno-error=maybe-uninitialized
)
