// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
#include "integritychecker.h"

#include <KLocalizedString>

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>

namespace KTune
{

namespace
{

QString extractFirstExecBinary(const QString &rawExec)
{
    QString s = rawExec.trimmed();
    if (s.isEmpty()) {
        return {};
    }
    // Strip leading quotes or env VAR=val prefixes
    QStringList tokens = QProcess::splitCommand(s);
    while (!tokens.isEmpty() && tokens.first().contains(QLatin1Char('=')) && !tokens.first().startsWith(QLatin1Char('/'))) {
        tokens.removeFirst();
    }
    if (tokens.isEmpty()) {
        return {};
    }
    if (tokens.first() == QLatin1String("env") && tokens.size() > 1) {
        tokens.removeFirst();
        while (!tokens.isEmpty() && tokens.first().contains(QLatin1Char('='))) {
            tokens.removeFirst();
        }
    }
    return tokens.isEmpty() ? QString() : tokens.first();
}

} // namespace

bool IntegrityChecker::isDesktopExecMissing(const QString &execLine, QString *resolvedBinOut)
{
    const QString bin = extractFirstExecBinary(execLine);
    if (resolvedBinOut) {
        *resolvedBinOut = bin;
    }
    if (bin.isEmpty()) {
        return false;
    }
    // Ignore shell builtins / wrapper prefixes handled smoothly by desktop runners
    static const QSet<QString> kBuiltins = {QStringLiteral("sh"), QStringLiteral("bash"), QStringLiteral("xdg-open"), QStringLiteral("flatpak"), QStringLiteral("env")};
    if (kBuiltins.contains(bin)) {
        return false;
    }
    if (bin.startsWith(QLatin1Char('/'))) {
        const QFileInfo fi(bin);
        return !fi.exists() || !fi.isExecutable();
    }
    return QStandardPaths::findExecutable(bin).isEmpty();
}

QList<BrokenEntry> IntegrityChecker::findBrokenSymlinks(const QString &dirPath, int maxDepth, const std::atomic_bool *cancel)
{
    QList<BrokenEntry> out;
    const QFileInfo rootFi(dirPath);
    if (!rootFi.exists() || !rootFi.isDir()) {
        return out;
    }
    QList<QPair<QString, int>> stack{{dirPath, 0}};
    while (!stack.isEmpty()) {
        if (cancel && cancel->load(std::memory_order_relaxed)) {
            break;
        }
        const auto [cur, depth] = stack.takeLast();
        const QDir d(cur);
        for (const QFileInfo &fi : d.entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot)) {
            if (fi.isSymLink()) {
                const QString target = fi.symLinkTarget();
                // QFileInfo::exists() follows symlinks: false means dangling symlink!
                if (!fi.exists()) {
                    BrokenEntry be;
                    be.kind = QStringLiteral("symlink");
                    be.path = fi.absoluteFilePath();
                    be.targetOrExec = target.isEmpty() ? fi.readSymLink() : target;
                    be.reason = i18nc("integrity", "The file this link points to no longer exists.");
                    out.append(be);
                }
                continue; // never recurse into symlinks
            }
            if (fi.isDir() && depth < maxDepth) {
                const QString n = fi.fileName();
                if (n == QLatin1String(".git") || n == QLatin1String("Cache") || n == QLatin1String("cache2")) {
                    continue;
                }
                stack.append({fi.absoluteFilePath(), depth + 1});
            }
        }
    }
    return out;
}

QList<BrokenEntry> IntegrityChecker::scanUserIntegrity(const std::atomic_bool *cancel)
{
    QList<BrokenEntry> out;
    const QString home = QDir::homePath();

    // 1) Validate user .desktop entries (applications + autostart)
    const QStringList desktopDirs = {
        QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation),
        QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + QStringLiteral("/autostart"),
    };
    for (const QString &dPath : desktopDirs) {
        const QDir d(dPath);
        if (!d.exists()) {
            continue;
        }
        for (const QFileInfo &fi : d.entryInfoList({QStringLiteral("*.desktop")}, QDir::Files | QDir::NoDotAndDotDot)) {
            if (cancel && cancel->load(std::memory_order_relaxed)) {
                return out;
            }
            QFile f(fi.absoluteFilePath());
            if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
                continue;
            }
            const QString content = QString::fromUtf8(f.readAll());
            QString execVal;
            QString tryExecVal;
            bool inMain = false;
            bool hidden = false;
            for (const QString &line : content.split(QLatin1Char('\n'))) {
                const QString t = line.trimmed();
                if (t.startsWith(QLatin1Char('['))) {
                    inMain = (t == QLatin1String("[Desktop Entry]"));
                    continue;
                }
                if (!inMain) {
                    continue;
                }
                if (t.startsWith(QLatin1String("Exec="))) {
                    execVal = t.mid(5).trimmed();
                } else if (t.startsWith(QLatin1String("TryExec="))) {
                    tryExecVal = t.mid(8).trimmed();
                } else if (t.startsWith(QLatin1String("Hidden=true"))) {
                    hidden = true;
                }
            }
            if (hidden) {
                continue;
            }
            QString missingBin;
            if (!tryExecVal.isEmpty() && isDesktopExecMissing(tryExecVal, &missingBin)) {
                out.append({QStringLiteral("desktop"), fi.absoluteFilePath(), missingBin,
                            i18nc("integrity", "The program is not installed: %1", missingBin)});
            } else if (!execVal.isEmpty() && isDesktopExecMissing(execVal, &missingBin)) {
                out.append({QStringLiteral("desktop"), fi.absoluteFilePath(), missingBin,
                            i18nc("integrity", "The program is not installed: %1", missingBin)});
            }
        }
    }

    // 2) Broken symlinks in ~/.config, ~/.local/bin, ~/.local/share/applications
    for (const QString &root : {home + QStringLiteral("/.config"), home + QStringLiteral("/.local/bin"), home + QStringLiteral("/.local/share/applications")}) {
        if (cancel && cancel->load(std::memory_order_relaxed)) {
            break;
        }
        out.append(findBrokenSymlinks(root, 3, cancel));
    }
    return out;
}

QList<PackageIntegrityIssue> IntegrityChecker::parsePacmanQkOutput(const QString &output)
{
    QList<PackageIntegrityIssue> out;
    // Matches lines like: "aviso: pkgname: /path/to/file (Arquivo ou diretório inexistente)" or "warning: pkg: ..."
    static const QRegularExpression reWarn(QStringLiteral("^(?:warning|aviso):\\s*([^:]+):\\s*(.+)$"), QRegularExpression::CaseInsensitiveOption);
    QHash<QString, QStringList> grouped;
    for (const QString &line : output.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        const auto m = reWarn.match(line.trimmed());
        if (m.hasMatch()) {
            const QString pkg = m.captured(1).trimmed();
            const QString msg = m.captured(2).trimmed();
            grouped[pkg].append(msg);
        }
    }
    for (auto it = grouped.cbegin(); it != grouped.cend(); ++it) {
        QString summary = it.value().mid(0, 3).join(QStringLiteral(" | "));
        if (it.value().size() > 3) {
            summary += QStringLiteral(" (+%1 more)").arg(it.value().size() - 3);
        }
        out.append({it.key(), summary});
    }
    return out;
}

QList<PackageIntegrityIssue> IntegrityChecker::checkPackagesPacmanQk(const std::atomic_bool *cancel)
{
    if (QStandardPaths::findExecutable(QStringLiteral("pacman")).isEmpty()) {
        return {};
    }
    QProcess p;
    p.start(QStringLiteral("pacman"), {QStringLiteral("-Qk")});
    if (!p.waitForFinished(30000)) {
        p.kill();
        return {};
    }
    if (cancel && cancel->load(std::memory_order_relaxed)) {
        return {};
    }
    const QString out = QString::fromUtf8(p.readAllStandardError() + '\n' + p.readAllStandardOutput());
    return parsePacmanQkOutput(out);
}

} // namespace KTune
