#!/usr/bin/env bash
# Gate A candidate evidence for one exact commit, from a git-archive export.
set -u
SHA=$1; E=$2; W=$3; R=$4; CF=$5; AL=$6
rm -rf "$W"; mkdir -p "$W/src" "$E"
git -C "$R" archive "$SHA" | tar -x -C "$W/src"
cd "$W/src"
X=(env -u WAYLAND_DISPLAY XDG_SESSION_TYPE=x11 LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a -s "-screen 0 1280x720x24")
step() { echo "$(date -u +%FT%TZ) $*" >> "$E/steps.log"; }
{
  echo "commit $(git -C "$R" rev-parse "$SHA")"; date -u +"start %FT%TZ"; uname -a
  cat /etc/os-release | grep PRETTY; gcc --version | head -1; clang --version | head -1
  cmake --version | head -1; ninja --version; python3 --version; "$CF" --version
  rpm -q glfw-devel mesa-libGL-devel libstdc++-static xorg-x11-server-Xvfb mesa-dri-drivers 2>/dev/null
  nproc; free -g | head -2
} > "$E/environment.log" 2>&1

for p in debug release sanitize clang-debug clang-sanitize; do
  step "configure $p"
  extra=(); [ "$p" = release ] && extra=(-DENGINE_BUILD_BENCHMARKS=ON)
  cmake --preset "$p" -G Ninja -B "$W/$p" -DENGINE_WARNINGS_AS_ERRORS=ON "${extra[@]}" > "$E/$p-configure.log" 2>&1; echo "exit=$?" >> "$E/$p-configure.log"
  step "build $p"
  cmake --build "$W/$p" -j6 > "$E/$p-build.log" 2>&1; echo "exit=$?" >> "$E/$p-build.log"
  step "test $p"
  ASAN_OPTIONS=detect_leaks=1:log_path="$W/$p-asan" UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1:log_path="$W/$p-ubsan" \
    "${X[@]}" ctest --test-dir "$W/$p" --output-on-failure --no-tests=error --repeat until-fail:2 --timeout 1200 \
    --output-junit "$E/$p.xml" > "$E/$p-ctest.log" 2>&1; echo "exit=$?" >> "$E/$p-ctest.log"
  mkdir -p "$W/$p-sanlogs"; mv "$W/$p"-asan* "$W/$p"-ubsan* "$W/$p-sanlogs/" 2>/dev/null
  python3 scripts/ci_summary.py --label "local-$p" --build-dir "$W/$p" --junit "$E/$p.xml" --min-tests 11 \
    --no-skips --sanitizer-logs "$W/$p-sanlogs" --json "$E/$p-summary.json" > "$E/$p-summary.log" 2>&1
  echo "exit=$?" >> "$E/$p-summary.log"
  "$W/$p/EngineTests" --list > "$E/$p-test-cases.log" 2>&1
done

step "negative controls"
{ "$W/debug/EngineTests" --intentional-failure; echo "intentional-failure exit=$?";
  "$W/debug/EngineTests" --filter=nonexistent-test; echo "nonexistent-filter exit=$?"; } > "$E/negative-controls.log" 2>&1

step "benchmarks"
for i in 1 2 3; do "$W/release/FoundationBench" > "$E/benchmark-foundation-$i.csv" 2>&1; done
"$W/release/Physics2DBench" > "$E/benchmark-physics2d.csv" 2>&1

step "install and relocated consumer"
{ cmake --install "$W/release" --prefix "$W/stage" && mv "$W/stage" "$W/relocated" &&
  cmake -DINSTALL_PREFIX="$W/relocated" -P cmake/CheckInstalledHeaders.cmake &&
  cmake -G Ninja -S tests/consumer -B "$W/consumer" -DCMAKE_PREFIX_PATH="$W/relocated" &&
  cmake --build "$W/consumer" && "$W/consumer/consumer"; echo "exit=$?"; } > "$E/install-consumer.log" 2>&1

step "source archive"
{ python3 scripts/source_archive.py && mkdir -p "$W/source-check" &&
  tar -xzf build/GameEngine-0.1.0-source.tar.gz -C "$W/source-check" &&
  cmake -G Ninja -S "$W/source-check/GameEngine-0.1.0" -B "$W/source-check/build" -DCMAKE_BUILD_TYPE=Release -DENGINE_WARNINGS_AS_ERRORS=ON &&
  cmake --build "$W/source-check/build" -j6 && ctest --test-dir "$W/source-check/build" -L unit --output-on-failure --no-tests=error;
  echo "exit=$?"; sha256sum build/GameEngine-0.1.0-source.tar.gz; } > "$E/source-archive.log" 2>&1

step "tsan audio"
{ cmake -G Ninja -S . -B "$W/tsan" -DCMAKE_BUILD_TYPE=Debug -DENGINE_ENABLE_TSAN=ON -DENGINE_BUILD_SANDBOX=OFF -DENGINE_WARNINGS_AS_ERRORS=ON &&
  cmake --build "$W/tsan" --target AudioTests -j6 &&
  TSAN_OPTIONS=halt_on_error=1 ctest --test-dir "$W/tsan" -L audio --output-on-failure --no-tests=error --repeat until-fail:2 --output-junit "$E/audio-tsan.xml";
  echo "exit=$?"; } > "$E/audio-tsan.log" 2>&1

step "package preset"
{ cmake --preset package -G Ninja -B "$W/package" -DENGINE_WARNINGS_AS_ERRORS=ON && cmake --build "$W/package" -j6 --target Platformer2D &&
  "${X[@]}" python3 scripts/package_platformer.py --build-dir "$W/package" --out "$W/pkg1" --runtime static --verify;
  echo "exit=$?"; ldd "$W/package/Platformer2D"; } > "$E/package-verify.log" 2>&1

step "format and workflow lint"
{ python3 scripts/format.py --check "$CF"; echo "format exit=$?"; "$AL" .github/workflows/ci.yml; echo "actionlint exit=$?"; } > "$E/format-actionlint.log" 2>&1

step "simulated soak 30 min"
"$W/release/PlatformerPlaythrough" --soak-minutes 30 > "$E/soak-30min-simulated.log" 2>&1; echo "exit=$?" >> "$E/soak-30min-simulated.log"

step "done"
date -u +"end %FT%TZ" >> "$E/environment.log"
