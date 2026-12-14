#!/usr/bin/env bash
# Check the actual optional package, not just the CPack component settings.
set -euo pipefail
[[ $# == 3 ]] || { echo "Usage: $0 runtime.deb calls.deb build-dir" >&2; exit 2; }
runtime=$1
calls=$2
build=$3
test "$(dpkg-deb -f "$runtime" Package)" = matterleast
test "$(dpkg-deb -f "$calls" Package)" = matterleast-calls-gstreamer
version=$(dpkg-deb -f "$runtime" Version)
test "$(dpkg-deb -f "$calls" Version)" = "$version"
test "$(dpkg-deb -f "$calls" Architecture)" = "$(dpkg-deb -f "$runtime" Architecture)"
depends=$(dpkg-deb -f "$calls" Depends)
for dep in "matterleast (= $version)" libgstreamer1.0-0 libgstreamer-plugins-base1.0-0 \
    libgstreamer-plugins-bad1.0-0 gstreamer1.0-plugins-base gstreamer1.0-plugins-good \
    gstreamer1.0-plugins-bad gstreamer1.0-nice; do
    grep -Fq "$dep" <<< "$depends"
done
grep -Fq matterleast-calls-gstreamer <<< "$(dpkg-deb -f "$runtime" Suggests)"
# Multimedia-enabled core packages can already depend on GStreamer for
# playback; never add a dependency on the optional Calls package itself.
core_dependencies=$(dpkg-deb -f "$runtime" Depends Pre-Depends Recommends)
if grep -Fq matterleast-calls-gstreamer <<< "$core_dependencies"; then
    echo "Calls must remain opt-in" >&2
    exit 1
fi
libdir=$(sed -n 's/^CMAKE_INSTALL_LIBDIR:PATH=//p' "$build/CMakeCache.txt")
test "$libdir" = "lib/$(dpkg-architecture -qDEB_HOST_MULTIARCH)"
plugin="usr/$libdir/matterleast/plugins/calls-gstreamer.so"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
dpkg-deb -x "$runtime" "$work/runtime"
dpkg-deb -x "$calls" "$work/calls"
test ! -e "$work/runtime/$plugin"
test -f "$work/calls/$plugin"
test ! -e "$work/calls/usr/bin/matterleast"
test ! -e "$work/calls/usr/include/matterleast/plugin"
test ! -e "$work/calls/usr/$libdir/matterleast/plugins/seasonal-snow.so"
file -b "$work/calls/$plugin" | grep -q '^ELF '
linked=$(ldd "$work/calls/$plugin")
grep -Fq libgstreamer <<< "$linked"
if grep -Fq 'not found' <<< "$linked"; then
    echo "$linked" >&2
    exit 1
fi
echo "Verified separate Calls DEB for $version: /$plugin"
