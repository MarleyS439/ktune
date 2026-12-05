// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
#pragma once

#include "types.h"

#include <QString>

namespace KTune
{

class NetProbe
{
public:
    static NetworkSnapshot collect();
    static ConnectivityProbeResult runLiveConnectivityTest();
    static bool resetWifiProfileDnsToAuto(const QString &profileName, QString *errorOut = nullptr);

    // Pure helpers for unit tests
    static int signalDbmToPercent(int dbm);
    static void parseIwRegGet(const QString &output, QString &globalCountryOut, QString &phyCountryOut);
    static QList<ListeningPort> parseSsListening(const QString &output);
};

} // namespace KTune
