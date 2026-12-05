// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
#pragma once

#include <QHash>
#include <QString>
#include <QStringList>

namespace KTune
{

enum class PathRisk {
    Ok = 0,        // may be offered for deletion
    Warn = 1,      // may be deleted, but the user is told why to think twice
    Protected = 2  // never offered: deleting it breaks something or loses data
};

struct PathVerdict {
    PathRisk risk = PathRisk::Ok;
    QString reason; // shown to the user; empty when risk is Ok
};

// Decides whether KTune may offer to delete a path, and explains the answer.
// One instance takes a snapshot of the files that running programs have open,
// so build one per scan and reuse it for every path of that scan.
class PathGuard
{
public:
    explicit PathGuard(const QString &homeDir = {}, bool sampleOpenFiles = true);

    PathVerdict classify(const QString &path) const;

    // Open by a running program (or its running executable).
    bool isOpen(const QString &path, QString *byProcess = nullptr) const;
    // Any file under dirPath is open.
    bool hasOpenFileUnder(const QString &dirPath, QString *byProcess = nullptr) const;

    QString home() const { return m_home; }
    QStringList cloudRoots() const { return m_cloudRoots; }
    // Repository root (the folder holding .git) of a path, or empty.
    QString gitWorkTreeOf(const QString &path) const;

    // Pure helpers, exposed for unit tests
    static bool isBackupRepoDir(const QString &dir);
    static bool isEncryptedVaultDir(const QString &dir);
    // Folders of the home folder where programs are installed (relative names).
    static QStringList programFolders();
    static bool isWinePrefixDir(const QString &dir);
    static QHash<QString, QString> sampleOpenFilesNow(); // path -> process name
    void setOpenFilesForTest(const QHash<QString, QString> &open) { m_open = open; }

private:
    enum AncestorKind { None = 0, BackupRepo = 1, Vault = 2, WinePrefix = 3 };
    AncestorKind ancestorKind(const QString &cleanPath) const;

    QString m_home;
    QStringList m_cloudRoots;
    QStringList m_containers; // protected as a whole: open them and choose inside
    QHash<QString, QString> m_open;
    mutable QHash<QString, int> m_dirKindCache;
    mutable QHash<QString, QString> m_gitRootCache;
};

} // namespace KTune
