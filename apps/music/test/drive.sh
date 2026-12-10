#!/bin/bash
# Inside the test container (try.sh run): a virtual X server, the player, then the steps.
SIZE=${SCREEN:-1920x1080}
Xvfb :99 -screen 0 "${SIZE}x24" -nolisten tcp >/dev/null 2>&1 &
export DISPLAY=:99
sleep 1
/app/music > /out/app.log 2>&1 &
app=$!
sleep 3
for step in "$@"; do
    case "$step" in
        key:*) xdotool key --delay 150 ${step#key:} ;;
        hold:*) xdotool keydown "${step#hold:}"; sleep 1; xdotool keyup "${step#hold:}" ;;
        wait:*) sleep "${step#wait:}" ;;
        shot:*) ffmpeg -loglevel error -y -f x11grab -video_size "$SIZE" -i :99 -frames:v 1 "/out/${step#shot:}.png" ;;
        mpris)
            for p in PlaybackStatus Metadata Position CanGoNext; do
                echo "$p: $(busctl --user get-property org.mpris.MediaPlayer2.music /org/mpris/MediaPlayer2 \
                    org.mpris.MediaPlayer2.Player "$p" 2>&1)"
            done >> /out/mpris.txt ;;
        call:*)
            busctl --user call org.mpris.MediaPlayer2.music /org/mpris/MediaPlayer2 \
                org.mpris.MediaPlayer2.Player ${step#call:} >> /out/mpris.txt 2>&1 ;;
    esac
done
kill -TERM "$app"
wait "$app"
echo "exit $?" >> /out/app.log
