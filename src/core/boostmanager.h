// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
#pragma once

#include "optimizer.h"
#include "types.h"

#include <QList>
#include <QString>

namespace KTune
{

class BoostManager
{
public:
    static QList<BoostProfileSpec> availableProfiles(bool scxInstalled);
    static BoostRollbackState loadRollbackState();
    static bool saveRollbackState(const BoostRollbackState &state);

    static ActionOutcome applyBoostProfile(const QString &profileId, const SystemSnapshot &currentSnapshot, QString *auditLogOut = nullptr);
    static ActionOutcome rollbackBoost(QString *auditLogOut = nullptr);
};

} // namespace KTune
