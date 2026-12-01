idf_component_register(
    SRCS
        "src/emu.c"
        "src/emu_stub.c"
    INCLUDE_DIRS "include"
    REQUIRES
        heap
        log
)
