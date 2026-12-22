// App/Taskbar tweaks (KDE Plasma): a see-through, glassy or frosted-plastic
// look for the taskbar and for app windows, each undone by unticking it.
#pragma once

#include <QMap>
#include <QString>

enum class Look { None, Transparent, Glassy, Plastic };

// The look a target has after a checkbox of `clicked` was ticked or unticked.
Look toggledLook(Look current, Look clicked, bool on);

// Taskbar: a Plasma theme of roofce's own that keeps the user's theme for
// everything (FallbackTheme) and only changes the blur and tint behind it.
QString taskbarThemeName(Look look);
QString taskbarPlasmarc(Look look, const QString &fallbackTheme);

// Apps: the KWin window rule (kwinrulesrc keys) and Better Blur DX's settings.
QMap<QString, QString> appRule(Look look);
QMap<QString, QString> appBlur(Look look);

// Only KDE Plasma lets roofce do this.
bool tweaksSupported();
// Better Blur DX, the KWin effect that blurs behind any window.
bool betterBlurInstalled();
// The command that installs it on this system, or empty when roofce doesn't know one.
QString betterBlurInstallCommand();

Look savedLook(const char *target); // "taskbar" or "apps"
// Applies a look (Look::None restores what was there before); false and
// `error` set when it could not.
bool applyTaskbar(Look look, QString &error);
bool applyApps(Look look, QString &error);
