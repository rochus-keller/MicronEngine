QMAKE_CFLAGS += -std=c99 -D_POSIX_C_SOURCE=200809L # _POSIX_C_SOURCE=200809L because otherwise struct timespec in utils.c is unknown
DEFINES += FORCE_C99
CONFIG -= c++11 c++14 c++17

greaterThan(QT_MINOR_VERSION, 6) {
    QMAKE_CXXFLAGS += -std=c++11
}else {
    QMAKE_CXXFLAGS += -std=c++98
}

INCLUDEPATH += \
    . .. \
    $$PWD/thirdparty \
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


SOURCES += $$PWD/thirdparty/rv32emu/emulate.c \
        $$PWD/VmDebugger.cpp \
        $$PWD/thirdparty/rv32emu/decode.c \
        $$PWD/thirdparty/rv32emu/riscv.c \
        $$PWD/thirdparty/rv32emu/io.c \
        $$PWD/thirdparty/rv32emu/map.c \
        $$PWD/thirdparty/rv32emu/mpool.c \
        $$PWD/thirdparty/rv32emu/cache.c \
        $$PWD/thirdparty/rv32emu/utils.c \
        $$PWD/thirdparty/rv32emu/log.c \
        $$PWD/thirdparty/rv32emu/elf.c \
        $$files($$PWD/thirdparty/softfloat/*.c) $$files($$PWD/thirdparty/softfloat/RISCV/*.c)


HEADERS += \
    $$PWD/Cpu.h \
    $$PWD/ElfImage.h \
    $$PWD/Rv32Cpu.h \
    $$PWD/VmDebugger.h \
    $$PWD/WirthBoard.h \
    $$PWD/WirthScreen.h \
    $$PWD/DebugInfo.h \
    $$PWD/SourceMap.h \
    $$PWD/Session.h \
    $$PWD/Runner.h \
    $$PWD/DapServer.h \
    $$PWD/Unwinder.h \
    $$PWD/DwarfReader.h

SOURCES += \
    $$PWD/ElfImage.cpp \
    $$PWD/Rv32Bridge.c \
    $$PWD/Rv32Cpu.cpp \
    $$PWD/WirthBoard.cpp \
    $$PWD/WirthScreen.cpp \
    $$PWD/SourceMap.cpp \
    $$PWD/Session.cpp \
    $$PWD/Runner.cpp \
    $$PWD/DapServer.cpp \
    $$PWD/Unwinder.cpp \
    $$PWD/DebugInfo.cpp

