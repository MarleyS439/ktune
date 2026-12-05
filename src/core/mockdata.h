// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
#pragma once

#include "types.h"

namespace KTune
{

class MockData
{
public:
    static SystemSnapshot systemSnapshot();
    static NetworkSnapshot networkSnapshot();
    static QList<CleanTarget> cleanTargets();
    static QList<ProcessEntry> processes();
    static QList<BrokenEntry> brokenEntries();
    static QList<StartupItem> startupItems();
};

} // namespace KTune
