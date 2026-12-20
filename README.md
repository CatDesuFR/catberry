# catberry for Android

The catberry app for Android phones: installs and updates Catberry's Mod Menu
(cbmm) in Geometry Dash 2.2074 through the Geode launcher, checks for
updates, and shows the catberry creators.

- **Dashboard**: Geode and cbmm status, **Check for updates**, latest releases.
- **Tools**: install / update / remove cbmm. The PC tools are listed as PC only.
- **Creators**: profile cards.

Get the APK from the newest `android-v*` release.

## Building

```
ci/build-apk.sh debug     # out/catberry-android.apk
ci/build-apk.sh debug ac  # out/catberry-ac.apk (mtools: out/catberry-mtools.apk)
ci/build-apk.sh test      # unit tests
ci/build-apk.sh release   # signed with ~/.config/catberry/android-key.jks
```

Everything runs in podman (image `localhost/catberry-apk`, from
`ci/android.Containerfile`).
