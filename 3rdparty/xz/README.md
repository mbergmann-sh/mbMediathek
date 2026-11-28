# liblzma (bundled)

Decoder part of liblzma from **xz 5.6.4** (https://github.com/tukaani-project/xz, tag v5.6.4,
commit ac50df0d89ce73f30430b8174e578071cbb4e056), unchanged. Only the files needed to decode
`.xz` streams (LZMA1/LZMA2, CRC32/CRC64/SHA-256) are included; `config.h` is hand-written
for portable C without assembler and threads. Compiled into mbMediathek via `xz.pri`, so no
external library is needed on Windows, Linux or macOS.

Licence: 0BSD (see `COPYING.0BSD`), compatible with the GPL of mbMediathek. Authors: see `AUTHORS`.
