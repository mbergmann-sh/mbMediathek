#!/bin/sh
# Stand-in for ffmpeg used by the tests: prints progress like ffmpeg and writes the last argument.
for last; do :; done
echo "Input #0, hls, from 'x':" >&2
echo "  Duration: 00:00:10.00, start: 0.000000, bitrate: 0 kb/s" >&2
printf "frame=  10 fps=0.0 q=-1.0 size=     256kB time=00:00:05.00 bitrate= 1.0kbits/s speed=10x\r" >&2
printf "frame=  20 fps=0.0 q=-1.0 Lsize=     512kB time=00:00:10.00 bitrate= 1.0kbits/s speed=10x\n" >&2
echo "fake video" > "$last"
exit 0
