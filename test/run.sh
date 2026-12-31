#!/bin/bash
# The tests in the kit's MAME, without a window: TIPI's service with an own empty disk in build/tipi-home,
# first without, then with the plugin; the test server's verdict counts.
set -u
cd "$(dirname "$0")/.."; DEV=${DEV:?}; PORT=${PORT:-6510}
if (exec 3<>/dev/tcp/127.0.0.1/9901) 2>/dev/null; then
    echo "a TIPI service runs already (port 9901): stop it first, the test needs its own"; exit 1
fi
bad=0; mkdir -p build
for plugin in 0 1; do
    [ $plugin = 1 ] && echo "=== TIPI with the plugin" || echo "=== TIPI without the plugin"
    make -s all PLUGIN=$plugin PORT="$PORT" SERVER=127.0.0.1 DEV="$DEV" > build/build.log 2>&1 || { cat build/build.log; exit 1; }
    home=$PWD/build/tipi-home$plugin; mkdir -p "$home/tipi_disk/PLUGINS"
    [ $plugin = 0 ] || cp plugin/26.py "$home/tipi_disk/PLUGINS/"
    python3 -I test/testserver.py "$PORT" 60 > build/server$plugin.log 2>&1 & srv=$!
    TIPI_HOME=$home TIPI=1 "$DEV/tools/ti.sh" shot "$PWD/build/FNTEST1" '' "${SHOT_MS:-45000}" > build/emu$plugin.log 2>&1
    cp "$DEV/build/shot.png" build/shot$plugin.png 2>/dev/null
    # a moment for the last lines, then the server has its verdict or gets none any more
    for ((i = 0; i < 20; i++)); do kill -0 $srv 2>/dev/null || break; sleep 0.1; done
    kill $srv 2>/dev/null; wait $srv && ok=PASS || { ok=FAIL; bad=1; }
    cat build/server$plugin.log; [ $ok = PASS ] || cat build/emu$plugin.log
    echo "TEST $ok"
done
exit $bad
