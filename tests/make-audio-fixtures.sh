#!/usr/bin/env bash
# Generates the MP3 fixtures for mp3audio_test. Needs ffmpeg and lame.
# Usage: make-audio-fixtures.sh <output-dir>
set -euo pipefail
OUT=${1:?usage: $0 <output-dir>}
mkdir -p "$OUT"

# Alternating noise bursts and tones: the changing complexity makes the encoder
# lean on the bit reservoir.
ffmpeg -v error -y -f lavfi \
    -i "aevalsrc='0.3*sin(2*PI*(300+200*t)*t)+0.5*(random(0)-0.5)*lt(mod(t,0.4),0.12)|0.3*sin(2*PI*550*t)+0.5*(random(1)-0.5)*lt(mod(t,0.55),0.1)':s=44100:d=5" \
    "$OUT/source.wav"

enc() { lame --quiet "${@:2}" "$OUT/source.wav" "$OUT/$1.mp3"; }
enc cbr128 -b 128
enc cbr128-crc -b 128 -p
enc cbr128-notag -b 128 -t
enc cbr256 -b 256
enc cbr320 -b 320
enc vbr -V 2
enc mono -m m -b 64
enc mpeg2 --resample 22.05 -b 56
enc mpeg2-mono --resample 24 -m m -b 160
enc mpeg25 --resample 11.025 -m m -b 16
ffmpeg -v error -y -i "$OUT/source.wav" -c:a libmp3lame -q:a 4 "$OUT/ffmpeg-vbr.mp3"
rm "$OUT/source.wav"
