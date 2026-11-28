# Bundled liblzma (xz 5.6.4, decoder only), so that no external library is needed.
# Licence: 0BSD (see COPYING.0BSD). Upstream: https://github.com/tukaani-project/xz
# Include this file instead of linking -llzma. CONFIG+=system_lzma uses the system
# library instead (e.g. for distribution packages).

DEFINES += LZMA_API_STATIC
INCLUDEPATH += $$PWD/liblzma/api

# Private include paths and defines only for the C files, so they do not leak into C++ code.
XZ_INC = $$PWD $$PWD/common $$PWD/liblzma/api $$PWD/liblzma/common $$PWD/liblzma/check \
         $$PWD/liblzma/lz $$PWD/liblzma/lzma $$PWD/liblzma/rangecoder $$PWD/liblzma/simple $$PWD/liblzma/delta
for(dir, XZ_INC): QMAKE_CFLAGS += -I$$shell_quote($$dir)
QMAKE_CFLAGS += -DHAVE_CONFIG_H
msvc: QMAKE_CFLAGS += -wd4244 -wd4267
else: QMAKE_CFLAGS += -Wno-unused-parameter

SOURCES += \
    $$PWD/liblzma/check/check.c \
    $$PWD/liblzma/check/crc32_fast.c \
    $$PWD/liblzma/check/crc32_table.c \
    $$PWD/liblzma/check/crc64_fast.c \
    $$PWD/liblzma/check/crc64_table.c \
    $$PWD/liblzma/check/sha256.c \
    $$PWD/liblzma/common/block_decoder.c \
    $$PWD/liblzma/common/block_header_decoder.c \
    $$PWD/liblzma/common/block_util.c \
    $$PWD/liblzma/common/common.c \
    $$PWD/liblzma/common/filter_common.c \
    $$PWD/liblzma/common/filter_decoder.c \
    $$PWD/liblzma/common/filter_flags_decoder.c \
    $$PWD/liblzma/common/index_hash.c \
    $$PWD/liblzma/common/stream_decoder.c \
    $$PWD/liblzma/common/stream_flags_common.c \
    $$PWD/liblzma/common/stream_flags_decoder.c \
    $$PWD/liblzma/common/vli_decoder.c \
    $$PWD/liblzma/common/vli_size.c \
    $$PWD/liblzma/lz/lz_decoder.c \
    $$PWD/liblzma/lzma/lzma2_decoder.c \
    $$PWD/liblzma/lzma/lzma_decoder.c
