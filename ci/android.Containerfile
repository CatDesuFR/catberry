# Build image for the catberry Android app: JDK 17, Android SDK 35, Gradle 8.11.1.
# The two zips are downloaded on the host by ci/build-apk.sh (podman downloads
# are flaky here); sdkmanager retries its own downloads.
FROM docker.io/library/ubuntu:26.04
RUN for i in 1 2 3; do apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
        openjdk-17-jdk-headless unzip ca-certificates && break; sleep 5; done && rm -rf /var/lib/apt/lists/*
ENV ANDROID_HOME=/opt/android-sdk
COPY commandlinetools-linux-11076708_latest.zip gradle-8.11.1-bin.zip /tmp/
RUN mkdir -p $ANDROID_HOME/cmdline-tools && unzip -q /tmp/commandlinetools-linux-11076708_latest.zip -d /tmp/clt \
    && mv /tmp/clt/cmdline-tools $ANDROID_HOME/cmdline-tools/latest \
    && unzip -q /tmp/gradle-8.11.1-bin.zip -d /opt && mv /opt/gradle-8.11.1 /opt/gradle && rm -rf /tmp/*.zip /tmp/clt
ENV PATH=/opt/gradle/bin:$ANDROID_HOME/cmdline-tools/latest/bin:$ANDROID_HOME/build-tools/35.0.0:$PATH
RUN yes | sdkmanager --licenses >/dev/null \
    && for i in 1 2 3 4 5; do sdkmanager "platforms;android-35" "build-tools;35.0.0" "platform-tools" && break; sleep 5; done
