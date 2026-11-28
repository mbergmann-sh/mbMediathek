/* Hand-written configuration for the bundled liblzma decoder (xz 5.6.4).
 * Only what mbMediathek needs: .xz stream decoding with LZMA1/LZMA2 and
 * CRC32/CRC64/SHA-256 checks, portable C (no assembler, no threads). */
#ifndef MBM_XZ_CONFIG_H
#define MBM_XZ_CONFIG_H
#define HAVE_STDBOOL_H 1
#define HAVE__BOOL 1
#define HAVE_STDINT_H 1
#define HAVE_INTTYPES_H 1
#define HAVE_CHECK_CRC32 1
#define HAVE_CHECK_CRC64 1
#define HAVE_CHECK_SHA256 1
#define HAVE_DECODERS 1
#define HAVE_DECODER_LZMA1 1
#define HAVE_DECODER_LZMA2 1
#define HAVE_VISIBILITY 0
#define SIZEOF_SIZE_T __SIZEOF_SIZE_T__
#endif
