#!/bin/sh
# Збирає приклад з FFmpeg і запускає тести. Потрібні ffmpeg і pkg-config (на Mac: Homebrew)
set -e
cd "$(dirname "$0")"
OUT=../../build/ffmpeg
mkdir -p "$OUT"

# Тестове відео: 2 секунди, 30 кадрів на секунду = 60 кадрів
[ -f "$OUT/test.mp4" ] || ffmpeg -loglevel error -f lavfi -i testsrc=size=320x240:rate=30 -t 2 -c:v mpeg4 "$OUT/test.mp4"
echo "це не відео" > "$OUT/broken.mp4"

c++ -std=c++20 -O1 -g -Wall -Wextra *.cpp $(pkg-config --cflags --libs libavformat libavcodec libavutil) -o "$OUT/test_video"
"$OUT/test_video" "$OUT"
