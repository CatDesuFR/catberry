# Android build image for cbmm (GD 2.2074, Geode 4.10.2): the NDK, cmake,
# ninja and a host compiler for Geode's codegen. Built by build-android.sh.
FROM docker.io/library/ubuntu:26.04
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
        ca-certificates curl unzip git cmake ninja-build clang lld python3 zip \
    && rm -rf /var/lib/apt/lists/*
# NDK r28c: the newest when Geode 4.10.2 was released (its CI used the latest NDK).
# Downloaded on the host by build-android.sh (downloads inside podman are flaky here).
COPY ndk.zip /tmp/ndk.zip
RUN unzip -q /tmp/ndk.zip -d /opt && rm /tmp/ndk.zip && mv /opt/android-ndk-r28c /opt/ndk
ENV ANDROID_NDK_ROOT=/opt/ndk
