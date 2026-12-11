// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
#include "optimizer.h"
#include "privilegeexec.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QProcess>
#include <QStandardPaths>

namespace KTune
{

namespace
{

// QProcess::execute() waits forever; a hung systemctl/balooctl6 would
// freeze the caller. Returns the exit code, or -1 on timeout/failure.
int runBounded(const QString &program, const QStringList &args, int timeoutMs = 15000)
{
    QProcess p;
    p.start(program, args);
    if (!p.waitForFinished(timeoutMs)) {
        p.kill();
        p.waitForFinished(500);
        return -1;
    }
    return p.exitStatus() == QProcess::NormalExit ? p.exitCode() : -1;
}


ActionOutcome runProcess(const QString &exe, const QStringList &args, int timeoutMs = 45000)
{
    ActionOutcome res;
    QProcess p;
    p.start(exe, args);
    if (!p.waitForFinished(timeoutMs)) {
        p.kill();
        res.message = i18nc("error", "%1 took too long to respond.", exe);
        return res;
    }
    const QString out = QString::fromUtf8(p.readAllStandardOutput() + p.readAllStandardError()).trimmed();
    if (p.exitCode() == 126 || p.exitCode() == 127) {
        res.cancelled = true;
        res.message = i18nc("polkit", "Cancelled. Nothing was changed.");
        return res;
    }
    res.ok = (p.exitCode() == 0);
    res.message = out.isEmpty() ? (res.ok ? i18nc("status", "Applied successfully.") : i18nc("status", "The command failed without saying why.")) : out;
    return res;
}

ActionOutcome runRootScript(const QString &script, int timeoutMs = 120000)
{
    const PrivilegedResult pr = PrivilegeExec::runRootScript(script, i18nc("sudo", "Change a system setting"), timeoutMs);
    ActionOutcome res;
    res.ok = pr.ok;
    res.cancelled = pr.cancelled;
    res.message = pr.output.isEmpty()
        ? (pr.ok ? i18nc("status", "Applied successfully.") : i18nc("status", "The command failed without saying why."))
        : pr.output;
    return res;
}

} // namespace

ActionOutcome Optimizer::switchScxScheduler(const QString &scheduler, const QString &mode)
{
    static const QStringList kAllowedSched = {
        QStringLiteral("none"), QStringLiteral("bpfland"), QStringLiteral("lavd"), QStringLiteral("cosmos"), QStringLiteral("flash")
    };
    static const QStringList kAllowedModes = {
        QStringLiteral("auto"), QStringLiteral("gaming"), QStringLiteral("lowlatency"), QStringLiteral("powersave")
    };
    const QString s = scheduler.trimmed().toLower();
    const QString m = mode.trimmed().toLower();
    if (!kAllowedSched.contains(s) || !kAllowedModes.contains(m)) {
        return {false, false, i18nc("error", "Invalid scheduler or mode.")};
    }
    if (s == QLatin1String("none")) {
        return runProcess(QStringLiteral("scxctl"), {QStringLiteral("stop")});
    }
    const QString fullSched = QStringLiteral("scx_") + s;
    // scx_loader.toml uses CamelCase mode names ("LowLatency", not "Lowlatency").
    static const QHash<QString, QString> kModeToml = {
        {QStringLiteral("auto"), QStringLiteral("Auto")},
        {QStringLiteral("gaming"), QStringLiteral("Gaming")},
        {QStringLiteral("lowlatency"), QStringLiteral("LowLatency")},
        {QStringLiteral("powersave"), QStringLiteral("PowerSave")},
        {QStringLiteral("server"), QStringLiteral("Server")},
    };
    const QString titleMode = kModeToml.value(m, QStringLiteral("Auto"));
    const QString script = QStringLiteral(
        "systemctl enable --now scx_loader.service\n"
        "scxctl switch -s %1 -m %2 || scxctl start -s %1 -m %2\n"
        "if [ -f /etc/scx_loader.toml ]; then\n"
        "  sed -i 's/^default_sched = .*/default_sched = \"%3\"/' /etc/scx_loader.toml\n"
        "  sed -i 's/^default_mode = .*/default_mode = \"%4\"/' /etc/scx_loader.toml\n"
        "fi\n")
                               .arg(s, m, fullSched, titleMode);
    return runRootScript(script);
}

QString Optimizer::powerProfileLabel(const QString &id)
{
    if (id == QLatin1String("power-saver")) {
        return i18nc("power", "Power saver");
    }
    if (id == QLatin1String("performance")) {
        return i18nc("power", "Performance");
    }
    if (id == QLatin1String("balanced")) {
        return i18nc("power", "Balanced");
    }
    return id;
}

ActionOutcome Optimizer::setPowerProfile(const QString &profile)
{
    static const QStringList kAllowed = {QStringLiteral("power-saver"), QStringLiteral("balanced"), QStringLiteral("performance")};
    if (!kAllowed.contains(profile)) {
        return {false, false, i18nc("error", "Invalid power profile.")};
    }
    return runProcess(QStringLiteral("powerprofilesctl"), {QStringLiteral("set"), profile});
}

ActionOutcome Optimizer::setEarlyOomEnabled(bool enable, bool protectWayland)
{
    if (!enable) {
        return runRootScript(QStringLiteral("systemctl disable --now earlyoom.service || true\n"));
    }
    const QString avoidArg = protectWayland
        ? QStringLiteral("EARLYOOM_ARGS=\"-r 3600 -n --avoid '(^|/)(init|systemd|Xorg|kwin_wayland|plasmashell|agy|code|kate|sshd)$'\"")
        : QStringLiteral("EARLYOOM_ARGS=\"-r 3600 -n --avoid '(^|/)(init|systemd|Xorg|sshd)$'\"");

    const QString script = QStringLiteral(
        "if ! command -v earlyoom >/dev/null 2>&1; then\n"
        "  pacman -S --noconfirm --needed earlyoom\n"
        "fi\n"
        "cat <<'EOF' > /etc/default/earlyoom\n"
        "%1\n"
        "EOF\n"
        "systemctl enable --now earlyoom.service\n"
        "systemctl restart earlyoom.service\n")
                               .arg(avoidArg);
    return runRootScript(script);
}

ActionOutcome Optimizer::setWaitOnlineEnabled(bool enable)
{
    if (enable) {
        return runRootScript(QStringLiteral("systemctl enable NetworkManager-wait-online.service\n"));
    }
    return runRootScript(QStringLiteral("systemctl disable --now NetworkManager-wait-online.service\n"));
}

ActionOutcome Optimizer::setWifiPowerSaveDisabled(bool disablePowersave)
{
    if (disablePowersave) {
        return runRootScript(QStringLiteral(
            "mkdir -p /etc/NetworkManager/conf.d\n"
            "printf '[connection]\\nwifi.powersave = 2\\n' > /etc/NetworkManager/conf.d/wifi-powersave-off.conf\n"
            "systemctl reload NetworkManager || true\n"
            "# Apply now too: a reload doesn't change the already active connection.\n"
            "for dev in $(iw dev 2>/dev/null | awk '/Interface/{print $2}'); do iw dev \"$dev\" set power_save off || true; done\n"));
    }
    return runRootScript(QStringLiteral(
        "rm -f /etc/NetworkManager/conf.d/wifi-powersave-off.conf\n"
        "systemctl reload NetworkManager || true\n"
        "for dev in $(iw dev 2>/dev/null | awk '/Interface/{print $2}'); do iw dev \"$dev\" set power_save on || true; done\n"));
}

namespace
{
const QString kFfBegin = QStringLiteral("// >>> KTune VA-API");
const QString kFfEnd = QStringLiteral("// <<< KTune VA-API");
const QString kChromBegin = QStringLiteral("# >>> KTune VA-API");
const QString kChromEnd = QStringLiteral("# <<< KTune VA-API");

// Lines older KTune versions wrote without markers (they owned the whole file).
const QStringList kLegacyLines = {
    QStringLiteral("// Configured by KTune"),
    QStringLiteral("user_pref(\"media.ffmpeg.vaapi.enabled\", true);"),
    QStringLiteral("user_pref(\"media.hardware-video-decoding.force-enabled\", true);"),
    QStringLiteral("user_pref(\"media.av1.enabled\", false);"),
    QStringLiteral("--ozone-platform=wayland"),
    QStringLiteral("--enable-features=AcceleratedVideoDecodeLinuxZeroCopyGL,AcceleratedVideoDecodeLinuxGL,AcceleratedVideoEncoder"),
};

QString readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly | QIODevice::Text) ? QString::fromUtf8(f.readAll()) : QString();
}

// Removes KTune's block (and legacy KTune lines), keeping everything else.
QString stripKTuneBlock(const QString &content, const QString &begin, const QString &end)
{
    QStringList out;
    bool inBlock = false;
    for (const QString &line : content.split(QLatin1Char('\n'))) {
        const QString t = line.trimmed();
        if (t == begin) {
            inBlock = true;
            continue;
        }
        if (t == end) {
            inBlock = false;
            continue;
        }
        if (!inBlock && !kLegacyLines.contains(t)) {
            out << line;
        }
    }
    while (!out.isEmpty() && out.last().trimmed().isEmpty()) {
        out.removeLast();
    }
    return out.join(QLatin1Char('\n'));
}

// Rewrites the file with KTune's block replaced (or removed when block is
// empty). Deletes the file if nothing but KTune's lines was in it.
bool updateKTuneBlock(const QString &path, const QString &begin, const QString &end, const QString &block)
{
    const QString kept = stripKTuneBlock(readAll(path), begin, end);
    QString content = kept;
    if (!block.isEmpty()) {
        if (!content.isEmpty()) {
            content += QLatin1Char('\n');
        }
        content += begin + QLatin1Char('\n') + block + end;
    }
    if (content.trimmed().isEmpty()) {
        return !QFileInfo::exists(path) || QFile::remove(path);
    }
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        return false;
    }
    f.write((content + QLatin1Char('\n')).toUtf8());
    return true;
}
} // namespace

ActionOutcome Optimizer::configureUserVaapi(bool enable, bool disableAv1InFirefox)
{
    const QString home = QDir::homePath();
    const QString envFile = home + QStringLiteral("/.config/environment.d/vaapi.conf");
    const QString chromFile = home + QStringLiteral("/.config/chromium-flags.conf");
    const QString mozillaBase = QDir(home + QStringLiteral("/.config/mozilla/firefox")).exists()
        ? home + QStringLiteral("/.config/mozilla/firefox")
        : home + QStringLiteral("/.mozilla/firefox");

    // libva picks the right driver (iHD, radeonsi, nvidia…) by itself, so no
    // LIBVA_DRIVER_NAME is forced. Remove the Intel-only override that older
    // versions wrote, but only if KTune generated that file.
    if (readAll(envFile).startsWith(QLatin1String("# Generated by KTune"))) {
        QFile::remove(envFile);
        QProcess env;
        env.start(QStringLiteral("systemctl"), {QStringLiteral("--user"), QStringLiteral("unset-environment"), QStringLiteral("LIBVA_DRIVER_NAME")});
        if (!env.waitForFinished(5000)) {
            env.kill();
        }
    }

    QString ffBlock;
    QString chromBlock;
    if (enable) {
        ffBlock = QStringLiteral("user_pref(\"media.ffmpeg.vaapi.enabled\", true);\n"
                                 "user_pref(\"media.hardware-video-decoding.force-enabled\", true);\n");
        if (disableAv1InFirefox) {
            ffBlock += QStringLiteral("user_pref(\"media.av1.enabled\", false);\n");
        }
        chromBlock = QStringLiteral("--enable-features=AcceleratedVideoDecodeLinuxZeroCopyGL,AcceleratedVideoDecodeLinuxGL,AcceleratedVideoEncoder\n");
    }

    bool ok = true;
    // Only touch chromium-flags.conf when enabling or when it already exists.
    if (enable || QFileInfo::exists(chromFile)) {
        ok = updateKTuneBlock(chromFile, kChromBegin, kChromEnd, chromBlock) && ok;
    }
    for (const QString &prof : QDir(mozillaBase).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString profDir = mozillaBase + QLatin1Char('/') + prof;
        if (!QFileInfo::exists(profDir + QStringLiteral("/prefs.js"))) {
            continue; // not a real profile
        }
        ok = updateKTuneBlock(profDir + QStringLiteral("/user.js"), kFfBegin, kFfEnd, ffBlock) && ok;
    }
    if (!ok) {
        return {false, false, i18nc("vaapi", "Some browser settings files could not be changed.")};
    }
    return {true, false, enable ? i18nc("vaapi", "Video playback on the GPU is on for Firefox and Chromium. Restart the browser to apply.")
                                : i18nc("vaapi", "Video playback on the GPU was turned off. Restart the browser to apply.")};
}

QString Optimizer::mergeBalooExclusions(const QString &existingBalooRc)
{
    static const QStringList devFilters = {
        QStringLiteral("*node_modules*"),
        QStringLiteral("*target*"),
        QStringLiteral("*.gradle*"),
        QStringLiteral("*.cargo*"),
        QStringLiteral("*cmake-build-*"),
        QStringLiteral("*__pycache__*"),
        QStringLiteral("*.venv*"),
        QStringLiteral("*build*"),
    };
    QStringList lines = existingBalooRc.split(QLatin1Char('\n'));
    bool foundGeneral = false;
    bool foundExclude = false;
    int insertIdx = -1;

    for (int i = 0; i < lines.size(); ++i) {
        const QString t = lines.at(i).trimmed();
        if (t.startsWith(QLatin1Char('['))) {
            if (foundGeneral && insertIdx < 0) {
                insertIdx = i;
            }
            foundGeneral = (t == QLatin1String("[General]"));
            continue;
        }
        if (!foundGeneral) {
            continue;
        }
        if (t.startsWith(QLatin1String("exclude filters="))) {
            QStringList cur = t.mid(16).split(QLatin1Char(','), Qt::SkipEmptyParts);
            for (const QString &df : devFilters) {
                if (!cur.contains(df)) {
                    cur.append(df);
                }
            }
            lines[i] = QStringLiteral("exclude filters=") + cur.join(QLatin1Char(','));
            foundExclude = true;
            break;
        }
    }

    if (!foundExclude) {
        const QString line = QStringLiteral("exclude filters=") + devFilters.join(QLatin1Char(','));
        if (insertIdx >= 0) {
            lines.insert(insertIdx, line);
        } else if (foundGeneral) {
            lines.append(line);
        } else {
            lines.append(QStringLiteral("[General]"));
            lines.append(line);
        }
    }
    return lines.join(QLatin1Char('\n'));
}

ActionOutcome Optimizer::configureBalooExclusions(bool enableExclusions)
{
    const QString cfgPath = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + QStringLiteral("/baloofilerc");
    QString existing;
    {
        QFile f(cfgPath);
        if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            existing = QString::fromUtf8(f.readAll());
        }
    }
    if (enableExclusions) {
        const QString updated = mergeBalooExclusions(existing);
        QDir().mkpath(QFileInfo(cfgPath).absolutePath());
        QFile f(cfgPath);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
            return {false, false, i18nc("baloo", "Could not change the file search settings.")};
        }
        f.write(updated.toUtf8());
        runBounded(QStringLiteral("balooctl6"), {QStringLiteral("restart")});
        return {true, false, i18nc("baloo", "File search now skips build and cache folders.")};
    }
    runBounded(QStringLiteral("balooctl6"), {QStringLiteral("restart")});
    return {true, false, QStringLiteral("Baloo unchanged.")};
}

ActionOutcome Optimizer::createSafetySnapshot(const QString &description)
{
    // A descrição vai como argumento (argv), não interpolada num script shell: dispensa saneamento
    // e remove qualquer risco de quebra/injeção por caracteres especiais na descrição.
    const PrivilegedResult pr = PrivilegeExec::runCommand(
        QStringLiteral("snapper"),
        {QStringLiteral("-c"), QStringLiteral("root"), QStringLiteral("create"),
         QStringLiteral("--description"), description,
         QStringLiteral("--cleanup-algorithm"), QStringLiteral("number")},
        i18nc("sudo", "Create a system restore snapshot"), 120000);
    ActionOutcome res;
    res.ok = pr.ok;
    res.cancelled = pr.cancelled;
    res.message = pr.output.isEmpty()
        ? (pr.ok ? i18nc("status", "Applied successfully.") : i18nc("status", "The command failed without saying why."))
        : pr.output;
    return res;
}

} // namespace KTune
