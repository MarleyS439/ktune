// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
#pragma once

#include <QString>
#include <QStringList>

namespace KTune
{

struct PrivilegedResult {
    bool ok = false;
    bool cancelled = false;
    int exitCode = -1;
    QString output;
};

class PrivilegeExec
{
public:
    static PrivilegedResult runCommand(const QString &program,
                                       const QStringList &args,
                                       const QString &reason = {},
                                       int timeoutMs = 120000);

    static PrivilegedResult runRootScript(const QString &script,
                                          const QString &reason = {},
                                          int timeoutMs = 120000);
};

} // namespace KTune
