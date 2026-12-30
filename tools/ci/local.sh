#!/bin/bash
# Quick regression of the engine on the Linux development host: streaming, a server that dies, a killed recording.
# usage: DISPLAY=:9 tools/ci/local.sh EXE
set -u; exe=$1; d=$(mktemp -d); fail=0
frames() { ffprobe -v error -count_packets -select_streams v -show_entries stream=nb_read_packets -of csv=p=0 "$1" 2>/dev/null | tr -d ,; }
judge() { if [ "${2:-0}" -ge "$3" ] 2>/dev/null; then echo "ok   $1 ($2)"; else echo "FAIL $1 (${2:-none}, wanted $3)"; fail=1; fi; }
serve() { ffmpeg -v error -y -listen 1 -i rtmp://127.0.0.1:19550/live/K -c copy "$1" 2>/dev/null; }
serve $d/a.flv & sleep 1; $exe stream rtmp://127.0.0.1:19550/live --key K --seconds 6 >$d/log 2>/dev/null; wait; judge "stream" "$(frames $d/a.flv)" 150
( timeout -s KILL 5 ffmpeg -v error -y -listen 1 -i rtmp://127.0.0.1:19550/live/K -c copy $d/b1.flv 2>/dev/null; sleep 1; serve $d/b2.flv ) & sleep 1
$exe stream rtmp://127.0.0.1:19550/live --key K --seconds 16 >$d/log 2>/dev/null; wait; grep -o "retries [0-9]*" $d/log; judge "stream after the server died" "$(frames $d/b2.flv)" 60
for c in mkv fmp4 mp4; do $exe record $d/k.$c --container $c --seconds 30 >/dev/null 2>&1 & p=$!; sleep 10; kill -9 $p; wait $p 2>/dev/null; judge "killed while recording $c" "$(frames $d/k.$c)" 90; done
$exe record $d/p.mp4 --seconds 8 --pause 2,5 >/dev/null 2>&1; judge "pause leaves 5 s" "$(frames $d/p.mp4)" 140
set +m; $exe record $d/z.mp4 --seconds 20 >/dev/null 2>&1 & p=$!; sleep 6; kill -STOP $p; sleep 8; kill -CONT $p; wait $p; judge "a freeze of 8 s is left out" "$(frames $d/z.mp4)" 300
for s in v a; do ffprobe -v error -select_streams $s -show_entries packet=pts_time -of csv=p=0 $d/z.mp4 | tr -d , | awk 'NR>1 && $1-p>.2 {exit 1} {p=$1}' || { echo "FAIL hole after a freeze ($s)"; fail=1; }; done
python3 -c "
import socket; s=socket.socket(); s.setsockopt(1,2,1); s.bind(('127.0.0.1',19666)); s.listen(5); c=[]
while True: c.append(s.accept()[0])" & m=$!; sleep .5; timeout -s KILL 30 $exe stream rtmp://127.0.0.1:19666/live --key K --seconds 4 >/dev/null 2>&1; [ $? = 137 ] && { echo "FAIL a silent server keeps the program from closing"; fail=1; }; kill $m
ffmpeg -v error -i $d/p.mp4 -f null - 2>&1 | grep -q . && { echo "FAIL decoding"; fail=1; }
rm -rf $d; [ $fail = 0 ] && echo "all local checks passed"; exit $fail
