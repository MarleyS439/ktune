// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
#include "privilegeexec.h"

#include <KLocalizedString>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QTemporaryFile>

namespace KTune
{

namespace
{

QString findAskpassBackend(QString &modeOut)
{
    // Prefer KTune's built-in Qt/KDE sudo askpass dialog when running from the ktune binary
    const QString appPath = QCoreApplication::applicationFilePath();
    if (!appPath.isEmpty() && QFileInfo(appPath).fileName() == QLatin1String("ktune") && QFileInfo::exists(appPath)) {
        modeOut = QStringLiteral("ktune");
        return appPath;
    }
    const QString ktuneBin = QStandardPaths::findExecutable(QStringLiteral("ktune"));
    if (!ktuneBin.isEmpty()) {
        modeOut = QStringLiteral("ktune");
        return ktuneBin;
    }
    const QString kdialog = QStandardPaths::findExecutable(QStringLiteral("kdialog"));
    if (!kdialog.isEmpty()) {
        modeOut = QStringLiteral("kdialog");
        return kdialog;
    }
    return {};
}

QString shellSingleQuote(const QString &s)
{
    QString out = s;
    out.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
    return QLatin1Char('\'') + out + QLatin1Char('\'');
}

// Authentication dialogs can stay open for a while; never time out sooner.
constexpr int kMinAuthTimeoutMs = 300000;

bool mentionsLockedAccount(const QString &out)
{
    return out.contains(QLatin1String("locked"), Qt::CaseInsensitive)
        || out.contains(QLatin1String("bloquead"), Qt::CaseInsensitive);
}

// Preferred path: pkexec, answered by the desktop's polkit agent (the normal
// KDE password dialog).
PrivilegedResult runWithPkexec(const QString &pkexec, const QString &program, const QStringList &args, int timeoutMs)
{
    PrivilegedResult res;
    const QString exe = program.startsWith(QLatin1Char('/')) ? program : QStandardPaths::findExecutable(program);
    if (exe.isEmpty()) {
        res.output = i18nc("polkit", "Program not found: %1", program);
        return res;
    }
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(pkexec, QStringList{exe} + args);
    if (!p.waitForFinished(qMax(timeoutMs, kMinAuthTimeoutMs))) {
        p.kill();
        p.waitForFinished(300);
        res.output = i18nc("polkit", "The password was not entered in time. Nothing was changed.");
        return res;
    }
    res.exitCode = p.exitCode();
    res.output = QString::fromUtf8(p.readAll()).trimmed();
    if (p.exitStatus() == QProcess::NormalExit && res.exitCode == 0) {
        res.ok = true;
        return res;
    }
    // pkexec: 126 = the dialog was dismissed, 127 = not authorized
    // (wrong password, locked account or no polkit agent).
    if (res.exitCode == 126) {
        res.cancelled = true;
        res.output = i18nc("polkit", "Cancelled. Nothing was changed.");
    } else if (res.exitCode == 127) {
        res.cancelled = true;
        res.output = i18nc("polkit", "Not authorized, so nothing was changed. The password may be wrong, or the account may be locked for a few minutes after several attempts.");
    }
    return res;
}

// Fallback when pkexec is missing: sudo with KTune's own password dialog.
PrivilegedResult runWithSudoAskpass(const QString &sudoExe, const QString &askpassExe, const QString &backendMode,
                                    const QString &program, const QStringList &args, const QString &reason, int timeoutMs)
{
    PrivilegedResult res;
    const QString runtimeDir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    const QString tmpl = (runtimeDir.isEmpty() ? QDir::tempPath() : runtimeDir) + QStringLiteral("/ktune-askpass-XXXXXX.sh");
    QTemporaryFile askpassScript(tmpl);
    askpassScript.setAutoRemove(true);
    if (!askpassScript.open()) {
        res.output = i18nc("sudo", "Could not open the password window.");
        return res;
    }

    const QString title = i18nc("sudo", "KTune — Administrator password");
    const QString promptMsg = reason.isEmpty()
        ? i18nc("sudo", "Enter your password to allow KTune to change the system:")
        : i18nc("sudo", "Enter your password to allow:\n%1", reason);

    QByteArray scriptBody;
    if (backendMode == QLatin1String("ktune")) {
        scriptBody = QStringLiteral("#!/bin/sh\nexec %1 --askpass %2\n")
                         .arg(shellSingleQuote(askpassExe), shellSingleQuote(promptMsg))
                         .toUtf8();
    } else {
        scriptBody = QStringLiteral("#!/bin/sh\nexec %1 --title %2 --password %3\n")
                         .arg(shellSingleQuote(askpassExe), shellSingleQuote(title), shellSingleQuote(promptMsg))
                         .toUtf8();
    }
    askpassScript.write(scriptBody);
    askpassScript.flush();
    const QString scriptPath = askpassScript.fileName();
    askpassScript.close();
    QFile::setPermissions(scriptPath, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);

    QProcess p;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("SUDO_ASKPASS"), scriptPath);
    p.setProcessEnvironment(env);
    p.start(sudoExe, QStringList{QStringLiteral("-A"), program} + args);
    if (!p.waitForFinished(qMax(timeoutMs, kMinAuthTimeoutMs))) {
        p.kill();
        p.waitForFinished(300);
        res.output = i18nc("sudo", "The administrator command took too long to respond.");
        return res;
    }

    res.exitCode = p.exitCode();
    res.output = QString::fromUtf8(p.readAllStandardOutput() + p.readAllStandardError()).trimmed();
    if (res.exitCode == 0) {
        res.ok = true;
        return res;
    }
    if (mentionsLockedAccount(res.output)) {
        res.cancelled = true;
        res.output = i18nc("sudo", "Your account is temporarily locked after several failed password attempts. Wait about 10 minutes, or run \"faillock --reset\" in a terminal, then try again.");
    } else if (res.output.contains(QLatin1String("no password was provided"), Qt::CaseInsensitive)
               || res.output.contains(QLatin1String("a password is required"), Qt::CaseInsensitive)
               || res.output.contains(QLatin1String("incorrect password"), Qt::CaseInsensitive)
               || res.output.contains(QLatin1String("nenhuma senha foi fornecida"), Qt::CaseInsensitive)
               || res.output.contains(QLatin1String("uma senha é necessária"), Qt::CaseInsensitive)
               || res.output.contains(QLatin1String("senha incorreta"), Qt::CaseInsensitive)) {
        res.cancelled = true;
        res.output = i18nc("sudo", "The password was cancelled or is wrong. Nothing was changed.");
    }
    return res;
}

} // namespace

PrivilegedResult PrivilegeExec::runCommand(const QString &program,
                                           const QStringList &args,
                                           const QString &reason,
                                           int timeoutMs)
{
    const QString pkexec = QStandardPaths::findExecutable(QStringLiteral("pkexec"));
    if (!pkexec.isEmpty()) {
        return runWithPkexec(pkexec, program, args, timeoutMs);
    }

    const QString sudoExe = QStandardPaths::findExecutable(QStringLiteral("sudo"));
    QString backendMode;
    const QString askpassExe = findAskpassBackend(backendMode);
    if (!sudoExe.isEmpty() && !askpassExe.isEmpty()) {
        return runWithSudoAskpass(sudoExe, askpassExe, backendMode, program, args, reason, timeoutMs);
    }

    PrivilegedResult res;
    res.output = i18nc("sudo", "This action needs administrator access, but neither pkexec nor sudo is installed.");
    return res;
}

PrivilegedResult PrivilegeExec::runRootScript(const QString &script, const QString &reason, int timeoutMs)
{
    return runCommand(QStringLiteral("bash"),
                      {QStringLiteral("-c"), QStringLiteral("set -e\n") + script},
                      reason,
                      timeoutMs);
}

} // namespace KTune
