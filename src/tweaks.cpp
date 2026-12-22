#include "tweaks.h"

#include "paths.h"

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>

namespace {

const char *const kRuleGroup = "roofce-apps";
const char *const kBlurGroup = "Effect-better-blur-dx";

QString lookWord(Look look) {
    switch (look) {
    case Look::Transparent: return "transparent";
    case Look::Glassy: return "glassy";
    case Look::Plastic: return "plastic";
    default: return QString();
    }
}

// Runs a program; its standard output, trimmed (empty when it failed).
QString run(const QString &program, const QStringList &args, bool *ok = nullptr) {
    QProcess p;
    p.start(program, args);
    bool done = p.waitForFinished(15000) && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
    if (ok) *ok = done;
    return done ? QString::fromUtf8(p.readAllStandardOutput()).trimmed() : QString();
}

QString readKde(const QString &file, const QString &group, const QString &key) {
    return run("kreadconfig6", {"--file", file, "--group", group, "--key", key});
}

bool writeKde(const QString &file, const QString &group, const QString &key, const QString &value) {
    bool ok = false;
    run("kwriteconfig6", {"--file", file, "--group", group, "--key", key, value}, &ok);
    return ok;
}

void deleteKde(const QString &file, const QString &group, const QString &key) {
    run("kwriteconfig6", {"--file", file, "--group", group, "--key", key, "--delete"});
}

bool reconfigureKwin() {
    bool ok = false;
    run("dbus-send", {"--session", "--type=method_call", "--dest=org.kde.KWin", "/KWin", "org.kde.KWin.reconfigure"}, &ok);
    return ok;
}

// Runs JavaScript in plasmashell (for the panels).
QString plasmaScript(const QString &script, bool *ok = nullptr) {
    return run("qdbus6", {"org.kde.plasmashell", "/PlasmaShell", "org.kde.PlasmaShell.evaluateScript", script}, ok);
}

QSettings &state() {
    static QSettings s(paths::settingsFile(), QSettings::IniFormat);
    s.sync();
    return s;
}

void saveLook(const char *target, Look look) {
    state().setValue(QString("tweaks/") + target, int(look));
    state().sync();
}

} // namespace

Look toggledLook(Look current, Look clicked, bool on) {
    if (on) return clicked;
    return current == clicked ? Look::None : current;
}

QString taskbarThemeName(Look look) { return "roofce-" + lookWord(look); }

QString taskbarPlasmarc(Look look, const QString &fallbackTheme) {
    QString fallback = fallbackTheme.isEmpty() || fallbackTheme.startsWith("roofce-") ? QString("default") : fallbackTheme;
    QString rc = "[Settings]\nFallbackTheme=" + fallback + "\n\n[AdaptiveTransparency]\nenabled=false\n\n";
    switch (look) {
    case Look::Transparent:
        rc += "[BlurBehindEffect]\nenabled=false\n\n[ContrastEffect]\nenabled=false\n";
        break;
    case Look::Glassy: // clear glass: blurred, a little more colourful
        rc += "[BlurBehindEffect]\nenabled=true\n\n[ContrastEffect]\nenabled=true\ncontrast=0.9\nintensity=0.9\nsaturation=1.9\n";
        break;
    case Look::Plastic: // frosted milky: blurred, brightened, washed out
        rc += "[BlurBehindEffect]\nenabled=true\n\n[ContrastEffect]\nenabled=true\ncontrast=0.6\nintensity=1.8\nsaturation=0.7\n";
        break;
    default:
        break;
    }
    return rc;
}

QMap<QString, QString> appRule(Look look) {
    if (look == Look::None) return {};
    int active = look == Look::Transparent ? 88 : look == Look::Glassy ? 85 : 80;
    return {
        {"Description", "roofce: " + lookWord(look) + " apps"},
        {"types", "33"}, // normal windows (1) and dialogs (32)
        {"opacityactive", QString::number(active)},
        {"opacityactiverule", "2"}, // force
        {"opacityinactive", QString::number(active - 10)},
        {"opacityinactiverule", "2"},
    };
}

QMap<QString, QString> appBlur(Look look) {
    if (look != Look::Glassy && look != Look::Plastic) return {};
    bool plastic = look == Look::Plastic;
    return {
        {"WindowClasses", ""},         // no exceptions:
        {"BlurMatching", "false"},     // every window not in the (empty) list
        {"BlurNonMatching", "true"},   // is blurred
        {"BlurDecorations", "true"},
        {"BlurStrength", plastic ? "14" : "8"},
        {"Brightness", plastic ? "135" : "100"},
        {"Saturation", plastic ? "80" : "150"},
        {"Contrast", "100"},
        {"NoiseStrength", plastic ? "12" : "3"},
    };
}

bool tweaksSupported() {
    return qEnvironmentVariable("XDG_CURRENT_DESKTOP").contains("KDE") &&
           !QStandardPaths::findExecutable("kwriteconfig6").isEmpty();
}

bool betterBlurInstalled() {
    for (const QString &dir : {"/usr/lib/qt6/plugins", "/usr/lib64/qt6/plugins", "/usr/lib/x86_64-linux-gnu/qt6/plugins"})
        if (QFile::exists(QString(dir) + "/kwin/effects/plugins/better_blur_dx.so")) return true;
    return false;
}

QString betterBlurInstallCommand() {
    // Plasma 6.8 and newer need the -git package until a release supports them.
    for (const char *helper : {"paru", "yay"})
        if (!QStandardPaths::findExecutable(helper).isEmpty())
            return QString(helper) + " -S --needed kwin-effects-better-blur-dx-git";
    if (!QStandardPaths::findExecutable("dnf").isEmpty())
        return "sudo dnf copr enable -y infinality/kwin-effects-better-blur-dx && sudo dnf install -y kwin-effects-better-blur-dx";
    return QString();
}

Look savedLook(const char *target) {
    int v = state().value(QString("tweaks/") + target, 0).toInt();
    return v >= 0 && v <= int(Look::Plastic) ? Look(v) : Look::None;
}

bool applyTaskbar(Look look, QString &error) {
    QSettings &s = state();
    QString current = readKde("plasmarc", "Theme", "name");
    if (current.isEmpty()) current = "default";
    // Remember the user's own theme and panel opacity the first time.
    if (!current.startsWith("roofce-")) s.setValue("tweaks/taskbar_theme", current);
    if (!s.contains("tweaks/panel_opacity")) {
        QString opacity = plasmaScript("print(panels().length ? panels()[0].opacity : '')");
        s.setValue("tweaks/panel_opacity", opacity.isEmpty() ? QString("adaptive") : opacity);
    }
    QString own = s.value("tweaks/taskbar_theme", "default").toString();
    bool ok = false;
    if (look == Look::None) {
        run("plasma-apply-desktoptheme", {own}, &ok);
        plasmaScript("panels().forEach(p => p.opacity = '" + s.value("tweaks/panel_opacity", "adaptive").toString() + "')");
        s.remove("tweaks/panel_opacity");
    } else {
        QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) +
                      "/plasma/desktoptheme/" + taskbarThemeName(look);
        QDir().mkpath(dir);
        QFile rc(dir + "/plasmarc"), meta(dir + "/metadata.json");
        if (!rc.open(QIODevice::WriteOnly) || !meta.open(QIODevice::WriteOnly)) {
            error = "Could not write " + dir;
            return false;
        }
        rc.write(taskbarPlasmarc(look, own).toUtf8());
        QString name = lookWord(look);
        name[0] = name[0].toUpper();
        meta.write(QString("{\n  \"KPlugin\": {\n    \"Id\": \"%1\",\n    \"Name\": \"roofce %2\",\n"
                           "    \"Description\": \"Your theme with roofce's %3 taskbar\",\n"
                           "    \"Authors\": [{ \"Name\": \"catberry roofce\" }],\n    \"Version\": \"1\",\n"
                           "    \"License\": \"GPL-2.0-or-later\"\n  },\n  \"X-Plasma-API-Minimum-Version\": \"6.0\"\n}\n")
                       .arg(taskbarThemeName(look), name, lookWord(look))
                       .toUtf8());
        rc.close();
        meta.close();
        // Applying the theme already in use does nothing: go through the user's own one.
        if (current == taskbarThemeName(look)) run("plasma-apply-desktoptheme", {own});
        run("plasma-apply-desktoptheme", {taskbarThemeName(look)}, &ok);
        plasmaScript("panels().forEach(p => p.opacity = 'translucent')");
    }
    if (!ok) {
        error = "Plasma did not accept the theme (plasma-apply-desktoptheme failed)";
        return false;
    }
    saveLook("taskbar", look);
    return true;
}

bool applyApps(Look look, QString &error) {
    QSettings &s = state();
    // The window rule: kwinrulesrc's [General] rules list names it.
    QStringList rules = readKde("kwinrulesrc", "General", "rules").split(',', Qt::SkipEmptyParts);
    for (const QString &key : appRule(Look::Plastic).keys()) deleteKde("kwinrulesrc", kRuleGroup, key);
    rules.removeAll(kRuleGroup);
    QMap<QString, QString> rule = appRule(look);
    for (auto it = rule.cbegin(); it != rule.cend(); ++it) writeKde("kwinrulesrc", kRuleGroup, it.key(), it.value());
    if (!rule.isEmpty()) rules << kRuleGroup;
    writeKde("kwinrulesrc", "General", "rules", rules.join(','));
    writeKde("kwinrulesrc", "General", "count", QString::number(rules.size()));

    // The blur behind them (Better Blur DX instead of KDE's own blur while on).
    QMap<QString, QString> blur = appBlur(look);
    if (!blur.isEmpty()) {
        if (!betterBlurInstalled()) {
            error = "Better Blur DX is not installed, so the apps are see-through but not blurred.";
        } else {
            if (!s.contains("tweaks/kde_blur")) s.setValue("tweaks/kde_blur", readKde("kwinrc", "Plugins", "blurEnabled"));
            for (auto it = blur.cbegin(); it != blur.cend(); ++it) writeKde("kwinrc", kBlurGroup, it.key(), it.value());
            writeKde("kwinrc", "Plugins", "blurEnabled", "false");
            writeKde("kwinrc", "Plugins", "better_blur_dxEnabled", "true");
        }
    } else if (s.contains("tweaks/kde_blur")) {
        writeKde("kwinrc", "Plugins", "better_blur_dxEnabled", "false");
        QString was = s.value("tweaks/kde_blur").toString();
        if (was.isEmpty()) deleteKde("kwinrc", "Plugins", "blurEnabled");
        else writeKde("kwinrc", "Plugins", "blurEnabled", was);
        s.remove("tweaks/kde_blur");
    }
    if (!reconfigureKwin()) {
        error = "KWin could not be told to reload its settings";
        return false;
    }
    saveLook("apps", look);
    return error.isEmpty();
}
