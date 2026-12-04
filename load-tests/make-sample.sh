#!/bin/sh
# Genera un video de prueba de 30 s a 720p con audio (lo usan los escenarios k6).
set -e
OUT="${1:-load-tests/muestra.mp4}"
ffmpeg -hide_banner -loglevel error -y -f lavfi -i testsrc2=duration=30:size=1280x720:rate=24 \
  -f lavfi -i sine=frequency=440:duration=30 -c:v libx264 -preset veryfast -pix_fmt yuv420p -c:a aac "$OUT"
echo "Generado $OUT"
