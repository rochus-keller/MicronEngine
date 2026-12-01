QT += gui widgets
QMAKE_CFLAGS += -std=c99 -D_POSIX_C_SOURCE=200809L # _POSIX_C_SOURCE=200809L because otherwise struct timespec in utils.c is unknown
DEFINES += FORCE_C99

INCLUDEPATH += \
    $$PWD \
    $$PWD/thirdparty/rv32emu \
    $$PWD/thirdparty/softfloat/include \
    $$PWD/thirdparty/softfloat/RISCV


QMAKE_CFLAGS += -Wno-unused-label

DEFINES += 'INLINE="static inline"'

DEFINES += \
    HAVE_MMAP=0 \
    RV32_MMIO_CALLBACKS \
    RV32_FEATURE_EXT_M=1 \
    RV32_FEATURE_EXT_A=1 \
    RV32_FEATURE_EXT_F=1 \
    RV32_FEATURE_EXT_C=0 \
    RV32_FEATURE_EXT_V=0 \
    RV32_FEATURE_Zba=0 \
    RV32_FEATURE_Zbb=0 \
    RV32_FEATURE_Zbc=0 \
    RV32_FEATURE_Zbs=0 \
    RV32_FEATURE_Zicond=0 \
    RV32_FEATURE_JIT=0 \
    RV32_FEATURE_T2C=0 \
    RV32_FEATURE_SDL=0 \
    RV32_FEATURE_SDL_MIXER=0 \
    RV32_FEATURE_GDBSTUB=0 \
    RV32_FEATURE_SYSTEM=0 \
    RV32_FEATURE_ELF_LOADER=0 \
    RV32_FEATURE_MOP_FUSION=0 \
    RV32_FEATURE_BLOCK_CHAINING=0 \
    RV32_FEATURE_LOG_COLOR=0 \
    RV32_FEATURE_ARCH_TEST=0 \
    RV32_FEATURE_RV32E=0 \
    RV32_FEATURE_FULL4G=0

DEFINES += \
    LITTLEENDIAN=1 \
    INLINE_LEVEL=5 \
    SOFTFLOAT_ROUND_ODD \
    SOFTFLOAT_FAST_INT64 \
    SOFTFLOAT_FAST_DIV64TO32


INCLUDEPATH += $$PWD/thirdparty
CONFIG -= c++11 c++14 c++17
greaterThan(QT_MINOR_VERSION, 6) {
    QMAKE_CXXFLAGS += -std=c++11
}else {
    QMAKE_CXXFLAGS += -std=c++98
}
SOURCES += $$PWD/thirdparty/rv32emu/emulate.c
SOURCES += $$PWD/thirdparty/rv32emu/decode.c
SOURCES += $$PWD/thirdparty/rv32emu/riscv.c
SOURCES += $$PWD/thirdparty/rv32emu/io.c
SOURCES += $$PWD/thirdparty/rv32emu/map.c
SOURCES += $$PWD/thirdparty/rv32emu/mpool.c
SOURCES += $$PWD/thirdparty/rv32emu/cache.c
SOURCES += $$PWD/thirdparty/rv32emu/utils.c
SOURCES += $$PWD/thirdparty/rv32emu/log.c
SOURCES += $$PWD/thirdparty/rv32emu/elf.c
SOURCES += $$files($$PWD/thirdparty/softfloat/*.c) $$files($$PWD/thirdparty/softfloat/RISCV/*.c)


HEADERS += \
    Cpu.h \
    ElfImage.h \
    Rv32Cpu.h \
    WirthBoard.h \
    WirthScreen.h

SOURCES += \
    ElfImage.cpp \
    Rv32Bridge.c \
    Rv32Cpu.cpp \
    WirthBoard.cpp \
    WirthScreen.cpp
