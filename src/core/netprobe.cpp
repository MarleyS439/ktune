// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
#include "netprobe.h"

#include <KLocalizedString>

#include <QElapsedTimer>
#include <QHostAddress>
#include <QHostInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTcpSocket>

namespace KTune
{

namespace
{

QString runNetCmd(const QString &exe, const QStringList &args, int timeoutMs = 2500)
{
    if (QStandardPaths::findExecutable(exe).isEmpty()) {
        return {};
    }
    QProcess p;
    // Output is parsed: force untranslated messages.
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C.UTF-8"));
    p.setProcessEnvironment(env);
    p.start(exe, args);
    if (!p.waitForFinished(timeoutMs)) {
        p.kill();
        p.waitForFinished(200);
        return {};
    }
    return QString::fromUtf8(p.readAllStandardOutput() + p.readAllStandardError()).trimmed();
}

} // namespace

int NetProbe::signalDbmToPercent(int dbm)
{
    if (dbm >= -30) {
        return 100;
    }
    if (dbm <= -95) {
        return 0;
    }
    return qBound(0, 2 * (dbm + 100), 100);
}

void NetProbe::parseIwRegGet(const QString &output, QString &globalCountryOut, QString &phyCountryOut)
{
    globalCountryOut.clear();
    phyCountryOut.clear();
    bool inPhy = false;
    for (const QString &line : output.split(QLatin1Char('\n'))) {
        const QString t = line.trimmed();
        if (t.startsWith(QLatin1String("phy#"))) {
            inPhy = true;
            continue;
        }
        if (t.startsWith(QLatin1String("country "))) {
            const QString code = t.mid(8).split(QLatin1Char(':')).first().trimmed();
            if (inPhy) {
                phyCountryOut = code;
            } else {
                globalCountryOut = code;
            }
        }
    }
}

QList<ListeningPort> NetProbe::parseSsListening(const QString &output)
{
    QList<ListeningPort> out;
    QSet<QString> seen;
    for (const QString &line : output.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        if (line.startsWith(QLatin1String("Netid"))) {
            continue;
        }
        const QStringList cols = line.trimmed().split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
        if (cols.size() < 5) {
            continue;
        }
        const QString proto = cols.at(0);
        const QString local = cols.at(4);
        const int lastColon = local.lastIndexOf(QLatin1Char(':'));
        if (lastColon <= 0) {
            continue;
        }
        const QString addr = local.left(lastColon);
        const QString port = local.mid(lastColon + 1);
        const QString key = proto + QLatin1Char('/') + addr + QLatin1Char(':') + port;
        if (seen.contains(key)) {
            continue;
        }
        seen.insert(key);
        ListeningPort lp;
        lp.proto = proto.toUpper();
        lp.address = addr;
        lp.port = port;
        const bool localOnly = addr.startsWith(QLatin1String("127.")) || addr.contains(QLatin1String("::1"));
        lp.exposure = localOnly ? i18nc("net", "Localhost only") : i18nc("net", "All interfaces");
        out.append(lp);
    }
    return out;
}

NetworkSnapshot NetProbe::collect()
{
    NetworkSnapshot ns;

    // Firewall
    if (runNetCmd(QStringLiteral("systemctl"), {QStringLiteral("is-active"), QStringLiteral("ufw.service")}) == QLatin1String("active")) {
        ns.firewallActive = true;
        ns.firewallName = QStringLiteral("UFW");
    } else if (runNetCmd(QStringLiteral("systemctl"), {QStringLiteral("is-active"), QStringLiteral("firewalld.service")}) == QLatin1String("active")) {
        ns.firewallActive = true;
        ns.firewallName = QStringLiteral("firewalld");
    }

    // Active interface via nmcli
    const QString devLines = runNetCmd(QStringLiteral("nmcli"), {QStringLiteral("-t"), QStringLiteral("-f"), QStringLiteral("DEVICE,TYPE,STATE,CONNECTION"), QStringLiteral("device")});
    QString activeConnName;
    for (const QString &line : devLines.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        const QStringList p = line.split(QLatin1Char(':'));
        if (p.size() >= 4 && p.at(2) == QLatin1String("connected") && p.at(1) != QLatin1String("loopback")) {
            ns.activeIface = p.at(0);
            // CONNECTION é o último campo e pode conter ':': reúne o restante em vez de truncar
            activeConnName = QStringList(p.mid(3)).join(QLatin1Char(':'));
            break;
        }
    }

    // Hardware name
    const QString pciOut = runNetCmd(QStringLiteral("lspci"), {});
    for (const QString &line : pciOut.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        if (line.contains(QLatin1String("Network controller"), Qt::CaseInsensitive)
            || line.contains(QLatin1String("Ethernet controller"), Qt::CaseInsensitive)) {
            const int idx = line.indexOf(QStringLiteral(": "));
            if (idx > 0) {
                ns.wifiChip = line.mid(idx + 2).trimmed();
                break;
            }
        }
    }

    if (!ns.activeIface.isEmpty()) {
        const QString linkOut = runNetCmd(QStringLiteral("iw"), {QStringLiteral("dev"), ns.activeIface, QStringLiteral("link")});
        for (const QString &line : linkOut.split(QLatin1Char('\n'))) {
            const QString t = line.trimmed();
            if (t.startsWith(QLatin1String("SSID:"))) {
                ns.activeSsid = t.mid(5).trimmed();
            } else if (t.startsWith(QLatin1String("freq:"))) {
                ns.freqMhz = int(t.mid(5).trimmed().toDouble());
                if (ns.freqMhz >= 5925) {
                    ns.bandText = QStringLiteral("6 GHz");
                } else if (ns.freqMhz >= 5000) {
                    ns.bandText = QStringLiteral("5 GHz");
                } else if (ns.freqMhz > 0) {
                    ns.bandText = QStringLiteral("2.4 GHz");
                }
            } else if (t.startsWith(QLatin1String("signal:"))) {
                static const QRegularExpression reSig(QStringLiteral("(-?\\d+)\\s*dBm"));
                if (const auto ms = reSig.match(t); ms.hasMatch()) {
                    ns.signalDbm = ms.captured(1).toInt();
                    ns.signalPct = signalDbmToPercent(ns.signalDbm);
                }
            } else if (t.startsWith(QLatin1String("rx bitrate:"))) {
                ns.bitrateText = t.mid(11).trimmed().split(QLatin1Char(' ')).mid(0, 2).join(QLatin1Char(' '));
            }
        }
        const QString psOut = runNetCmd(QStringLiteral("iw"), {QStringLiteral("dev"), ns.activeIface, QStringLiteral("get"), QStringLiteral("power_save")});
        ns.powerSaveOn = psOut.contains(QLatin1String("on"), Qt::CaseInsensitive);

        const QString devShow = runNetCmd(QStringLiteral("nmcli"), {QStringLiteral("-t"), QStringLiteral("-f"), QStringLiteral("IP4.ADDRESS,IP4.GATEWAY,IP6.ADDRESS,IP4.DNS"), QStringLiteral("device"), QStringLiteral("show"), ns.activeIface});
        for (const QString &line : devShow.split(QLatin1Char('\n'))) {
            if (line.startsWith(QLatin1String("IP4.ADDRESS")) && ns.ipv4Address.isEmpty()) {
                ns.ipv4Address = line.section(QLatin1Char(':'), 1).trimmed();
            } else if (line.startsWith(QLatin1String("IP4.GATEWAY")) && ns.gateway.isEmpty()) {
                ns.gateway = line.section(QLatin1Char(':'), 1).trimmed();
            } else if (line.startsWith(QLatin1String("IP6.ADDRESS")) && ns.ipv6Address.isEmpty()) {
                const QString v = line.section(QLatin1Char(':'), 1).trimmed();
                if (!v.startsWith(QLatin1String("fe80:"))) {
                    ns.ipv6Address = v;
                }
            } else if (line.startsWith(QLatin1String("IP4.DNS"))) {
                const QString d = line.section(QLatin1Char(':'), 1).trimmed();
                if (!d.isEmpty() && !ns.activeDnsServers.contains(d)) {
                    ns.activeDnsServers << d;
                }
            }
        }

        const QString resOut = runNetCmd(QStringLiteral("resolvectl"), {QStringLiteral("status"), ns.activeIface});
        ns.dotActive = resOut.contains(QLatin1String("+DNSOverTLS"));
    }

    parseIwRegGet(runNetCmd(QStringLiteral("iw"), {QStringLiteral("reg"), QStringLiteral("get")}), ns.regCountryGlobal, ns.regCountryPhy);

    // Audit saved Wi-Fi profiles for problematic DNS / DoT / IPv6 combos
    const QString connList = runNetCmd(QStringLiteral("nmcli"), {QStringLiteral("-t"), QStringLiteral("-f"), QStringLiteral("NAME,TYPE"), QStringLiteral("connection"), QStringLiteral("show")});
    for (const QString &line : connList.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        const int sep = line.lastIndexOf(QLatin1Char(':'));
        if (sep <= 0) {
            continue;
        }
        const QString name = line.left(sep);
        const QString type = line.mid(sep + 1);
        if (type != QLatin1String("802-11-wireless")) {
            continue;
        }
        const QString info = runNetCmd(QStringLiteral("nmcli"), {QStringLiteral("-t"), QStringLiteral("-f"),
                                                                QStringLiteral("ipv4.dns,ipv4.ignore-auto-dns,ipv6.method,connection.dns-over-tls"),
                                                                QStringLiteral("connection"), QStringLiteral("show"), name}, 1500);
        WifiProfileAudit wa;
        wa.name = name;
        wa.active = (name == activeConnName);
        for (const QString &row : info.split(QLatin1Char('\n'))) {
            const int c = row.indexOf(QLatin1Char(':'));
            if (c <= 0) {
                continue;
            }
            const QString k = row.left(c);
            const QString v = row.mid(c + 1).trimmed();
            if (k == QLatin1String("ipv4.dns")) {
                wa.ipv4Dns = v;
            } else if (k == QLatin1String("ipv4.ignore-auto-dns")) {
                wa.ignoreAutoDns = (v == QLatin1String("yes") || v == QLatin1String("sim"));
            } else if (k == QLatin1String("ipv6.method")) {
                wa.ipv6Method = v;
            } else if (k == QLatin1String("connection.dns-over-tls")) {
                wa.dotMode = v;
            }
        }
        if (wa.dotMode.contains(QLatin1String("yes")) || wa.dotMode.startsWith(QLatin1String("2"))) {
            if (!wa.ignoreAutoDns) {
                wa.hasIssue = true;
                wa.issueNote = i18nc("wifi audit", "Strict DoT with auto-DNS enabled can stall lookups.");
            } else if (wa.ipv4Dns.contains(QLatin1String("yandex"))) {
                wa.hasIssue = true;
                wa.issueNote = i18nc("wifi audit", "Remote Yandex DNS with strict DoT may increase latency.");
            }
        }
        ns.wifiProfiles.append(wa);
    }

    ns.listeningPorts = parseSsListening(runNetCmd(QStringLiteral("ss"), {QStringLiteral("-tuln")}));
    return ns;
}

ConnectivityProbeResult NetProbe::runLiveConnectivityTest()
{
    ConnectivityProbeResult res;

    QElapsedTimer tDns;
    tDns.start();
    const QHostInfo hi = QHostInfo::fromName(QStringLiteral("cloudflare.com"));
    res.dnsLatencyMs = int(tDns.elapsed());
    res.dnsOk = (hi.error() == QHostInfo::NoError && !hi.addresses().isEmpty());

    QHostAddress v4Addr;
    QHostAddress v6Addr;
    for (const QHostAddress &a : hi.addresses()) {
        if (a.protocol() == QAbstractSocket::IPv4Protocol && v4Addr.isNull()) {
            v4Addr = a;
        } else if (a.protocol() == QAbstractSocket::IPv6Protocol && v6Addr.isNull()) {
            v6Addr = a;
        }
    }
    if (v4Addr.isNull()) {
        v4Addr = QHostAddress(QStringLiteral("1.1.1.1"));
    }

    {
        QElapsedTimer t4;
        t4.start();
        QTcpSocket s4;
        s4.connectToHost(v4Addr, 443);
        res.ipv4Ok = s4.waitForConnected(2500);
        res.ipv4LatencyMs = res.ipv4Ok ? int(t4.elapsed()) : -1;
    }

    if (!v6Addr.isNull()) {
        QElapsedTimer t6;
        t6.start();
        QTcpSocket s6;
        s6.connectToHost(v6Addr, 443);
        res.ipv6Ok = s6.waitForConnected(2500);
        res.ipv6LatencyMs = res.ipv6Ok ? int(t6.elapsed()) : -1;
    }

    if (!res.dnsOk) {
        res.diagnosis = i18nc("net diag", "DNS resolution failed. Check active router or custom DNS servers.");
    } else if (res.ipv4Ok && !res.ipv6Ok) {
        res.diagnosis = i18nc("net diag", "IPv4 works cleanly (%1 ms), but IPv6 timed out — dual-stack sites may stall before falling back.", res.ipv4LatencyMs);
    } else if (res.ipv4Ok && res.ipv6Ok && res.ipv6LatencyMs > res.ipv4LatencyMs * 3) {
        res.diagnosis = i18nc("net diag", "IPv6 (%1 ms) is noticeably slower than IPv4 (%2 ms).", res.ipv6LatencyMs, res.ipv4LatencyMs);
    } else if (res.ipv4Ok) {
        res.diagnosis = i18nc("net diag", "DNS (%1 ms), IPv4 (%2 ms), and IPv6 (%3 ms) look healthy.",
                              res.dnsLatencyMs, res.ipv4LatencyMs, res.ipv6Ok ? QString::number(res.ipv6LatencyMs) : QStringLiteral("N/A"));
    } else {
        res.diagnosis = i18nc("net diag", "No external TCP connectivity detected.");
    }

    return res;
}

bool NetProbe::resetWifiProfileDnsToAuto(const QString &profileName, QString *errorOut)
{
    if (profileName.isEmpty()) {
        return false;
    }
    QProcess p;
    p.start(QStringLiteral("nmcli"),
            {QStringLiteral("connection"), QStringLiteral("modify"), profileName,
             QStringLiteral("ipv4.dns"), QString(),
             QStringLiteral("ipv6.dns"), QString(),
             QStringLiteral("ipv4.ignore-auto-dns"), QStringLiteral("no"),
             QStringLiteral("ipv6.ignore-auto-dns"), QStringLiteral("no"),
             QStringLiteral("connection.dns-over-tls"), QStringLiteral("-1")});
    if (!p.waitForFinished(5000)) {
        p.kill();
        if (errorOut) {
            *errorOut = QStringLiteral("nmcli timed out");
        }
        return false;
    }
    if (p.exitCode() != 0) {
        if (errorOut) {
            *errorOut = QString::fromUtf8(p.readAllStandardError() + p.readAllStandardOutput());
        }
        return false;
    }
    return true;
}

} // namespace KTune
