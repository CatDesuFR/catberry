#!/bin/sh
# Builds the catberry Android app in podman: ci/build-apk.sh [debug|release|test]
#   debug    out/catberry-android.apk (debug-signed)
#   release  out/catberry-android.apk signed with ~/.config/catberry/android-key.jks
#            (made on first use; back it up: losing it means users must
#            uninstall the app to update it)
#   test     the JVM unit tests
set -eu
mode=${1:-debug}
here=$(cd "$(dirname "$0")/.." && pwd)
cache="$HOME/.cache/catberry-apk"
mkdir -p "$cache/gradle" "$here/out"

if ! podman image exists localhost/catberry-apk; then
    for u in https://dl.google.com/android/repository/commandlinetools-linux-11076708_latest.zip \
             https://services.gradle.org/distributions/gradle-8.11.1-bin.zip; do
        f="$cache/$(basename "$u")"
        [ -f "$f" ] || curl -fL -C - --retry 5 -o "$f" "$u"
    done
    cp "$here/ci/android.Containerfile" "$cache/Containerfile"
    podman build -t localhost/catberry-apk -f "$cache/Containerfile" "$cache"
fi

keyargs=""
if [ "$mode" = release ]; then
    keydir=${XDG_CONFIG_HOME:-$HOME/.config}/catberry
    key="$keydir/android-key.jks"
    passfile="$keydir/android-key.pass"
    if [ ! -s "$key" ]; then
        mkdir -p "$keydir"
        (umask 077 && od -An -tx1 -N24 /dev/urandom | tr -d ' \n' >"$passfile")
        podman run --rm -v "$keydir:/key" localhost/catberry-apk keytool -genkeypair -keystore /key/android-key.jks \
            -alias catberry -keyalg RSA -keysize 4096 -validity 36500 -dname "CN=catberry" \
            -storepass "$(cat "$passfile")" -keypass "$(cat "$passfile")" >/dev/null
        echo "== made a new signing key in $key (back it up with $passfile)"
    fi
    export KEY_PASS="$(cat "$passfile")"
    keyargs="-v $keydir:/key:ro -e KEYSTORE=/key/android-key.jks -e KEY_PASS"
fi

case "$mode" in
    debug) task=assembleDebug; apk=app/build/outputs/apk/debug/app-debug.apk ;;
    release) task=assembleRelease; apk=app/build/outputs/apk/release/app-release.apk ;;
    test) task=testDebugUnitTest; apk="" ;;
    *) echo "usage: $0 [debug|release|test]" >&2; exit 2 ;;
esac

# shellcheck disable=SC2086
podman run --rm -v "$here:/src" -v "$cache/gradle:/root/.gradle" $keyargs -w /src localhost/catberry-apk \
    gradle --no-daemon -q "$task"
[ -z "$apk" ] || { cp "$here/$apk" "$here/out/catberry-android.apk"; echo "Built out/catberry-android.apk ($mode)"; }
