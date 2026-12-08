#!/bin/sh
set -eu
mkdir -p logs
make gui >logs/08_build_gui.txt 2>&1
run_demo() {
    program=$1
    index=$2
    LAB3_CAPTURE="logs/$index.png" "./$program" --demo >"logs/$index.txt" 2>&1 &
    pid=$!
    i=0
    while [ ! -s "logs/$index.png" ] && [ "$i" -lt 30 ]; do
        kill -0 "$pid" 2>/dev/null || break
        sleep 1
        i=$((i + 1))
    done
    kill "$pid" 2>/dev/null || :
    wait "$pid" 2>/dev/null || :
    test -s "logs/$index.png"
    cat "logs/$index.txt"
}
run_demo gui_demo 08_gui
run_demo editor 09_editor
{ cat sample.txt; echo "Edited in Lab3 GTK editor."; } | cmp - edited.txt
printf 'Open, append and save: PASS\n' >>logs/09_editor.txt
cat edited.txt >>logs/09_editor.txt
echo "ALL GUI CHECKS PASSED"
