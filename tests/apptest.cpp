// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
#include "tunecontroller.h"

#include <KLocalizedQmlContext>
#include <KLocalizedString>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlContext>
#include <QtTest>

class AppTest : public QObject
{
    Q_OBJECT

    struct FilterCase {
        QString page;
        QString listProperty;
        QString barProperty;
        QString query; // matches exactly one sample item
        QString category; // matches some sample items, but not all
    };

    void checkListFilter(const QString &page, QObject *obj)
    {
        static const QList<FilterCase> cases = {
            {QStringLiteral("CleanerPage"), QStringLiteral("visibleTargets"), QStringLiteral("filterBar"), QStringLiteral("GRÁDLE cache"), QStringLiteral("review")},
            {QStringLiteral("ProcessesPage"), QStringLiteral("visibleProcesses"), QStringLiteral("filterBar"), QStringLiteral("plasma"), QStringLiteral("protected")},
            {QStringLiteral("StartupPage"), QStringLiteral("visibleItems"), QStringLiteral("filterBar"), QStringLiteral("cups"), QStringLiteral("autostart")},
            {QStringLiteral("DiagnosticsPage"), QStringLiteral("visibleBroken"), QStringLiteral("brokenFilterBar"), QStringLiteral("old-tool"), QStringLiteral("desktop")},
            {QStringLiteral("HistoryPage"), QStringLiteral("visibleChanges"), QStringLiteral("filterBar"), QStringLiteral("cups"), QStringLiteral("active")},
        };
        for (const FilterCase &c : cases) {
            if (!page.contains(c.page)) {
                continue;
            }
            auto *bar = obj->property(qPrintable(c.barProperty)).value<QObject *>();
            QVERIFY2(bar, qPrintable(c.page));
            const auto shown = [&] {
                return obj->property(qPrintable(c.listProperty)).toList().size();
            };
            const auto total = shown();
            QVERIFY2(total > 1, qPrintable(c.page));

            bar->setProperty("query", c.query);
            QVERIFY2(shown() == 1, qPrintable(c.page));
            QVERIFY(bar->property("active").toBool());
            bar->setProperty("query", QStringLiteral("no such item"));
            QVERIFY2(shown() == 0, qPrintable(c.page));

            QVERIFY(QMetaObject::invokeMethod(bar, "reset"));
            QCOMPARE(shown(), total);
            QVERIFY(!bar->property("active").toBool());

            bar->setProperty("category", c.category);
            QVERIFY2(shown() > 0 && shown() < total, qPrintable(c.page));
            QVERIFY(QMetaObject::invokeMethod(bar, "reset"));
        }
    }

private Q_SLOTS:
    void qmlPagesLoadCleanly()
    {
        KLocalizedString::setApplicationDomain("ktune");
        // Sample data, so the list delegates are created too.
        TuneController controller(true, true);
        controller.refreshProcesses(QStringLiteral("rss"));
        controller.scanIntegrity();
        QQmlApplicationEngine engine;
        engine.rootContext()->setContextObject(new KLocalizedQmlContext(&engine));
        qmlRegisterSingletonInstance("app.ktune.backend", 1, 0, "Tune", &controller);

        const QStringList pages = {
            QStringLiteral("/src/app/qml/OverviewPage.qml"),
            QStringLiteral("/src/app/qml/CleanerPage.qml"),
            QStringLiteral("/src/app/qml/AnalyzerPage.qml"),
            QStringLiteral("/src/app/qml/PerformancePage.qml"),
            QStringLiteral("/src/app/qml/ProcessesPage.qml"),
            QStringLiteral("/src/app/qml/StartupPage.qml"),
            QStringLiteral("/src/app/qml/DiagnosticsPage.qml"),
            QStringLiteral("/src/app/qml/HistoryPage.qml"),
            QStringLiteral("/src/app/qml/Main.qml"),
        };

        std::unique_ptr<QObject> mainObj;
        for (const QString &rel : pages) {
            QQmlComponent comp(&engine, QUrl::fromLocalFile(QStringLiteral(KTUNE_SOURCE_DIR) + rel));
            QVERIFY2(comp.isReady(), qPrintable(rel + QStringLiteral(": ") + comp.errorString()));
            std::unique_ptr<QObject> obj(comp.create());
            QVERIFY2(obj != nullptr, qPrintable(rel + QStringLiteral(": ") + comp.errorString()));
            checkListFilter(rel, obj.get());
            if (QTest::currentTestFailed()) {
                return;
            }
            if (rel.endsWith(QLatin1String("Main.qml"))) {
                mainObj = std::move(obj);
            }
        }

        // Section switching, including "section/page" targets used by health actions
        const QList<QPair<QString, QString>> targets = {
            {QStringLiteral("storage"), QStringLiteral("storage/cleanup")},
            {QStringLiteral("storage/usage"), QStringLiteral("storage/usage")},
            {QStringLiteral("performance/processes"), QStringLiteral("performance/processes")},
            {QStringLiteral("startup"), QStringLiteral("startup/main")},
            {QStringLiteral("diagnostics/history"), QStringLiteral("diagnostics/history")},
            {QStringLiteral("overview"), QStringLiteral("overview/main")},
        };
        for (const auto &t : targets) {
            QVERIFY(QMetaObject::invokeMethod(mainObj.get(), "openSection", Q_ARG(QVariant, t.first)));
            QCOMPARE(mainObj->property("currentKey").toString(), t.second);
        }
        // Unknown targets are ignored
        QVERIFY(QMetaObject::invokeMethod(mainObj.get(), "openSection", Q_ARG(QVariant, QStringLiteral("network"))));
        QCOMPARE(mainObj->property("currentKey").toString(), QStringLiteral("overview/main"));
    }

    void clearedSelectionSurvivesANewScan()
    {
        TuneController ctrl(true, true);
        QVERIFY(!ctrl.selectedIds().isEmpty());
        ctrl.clearSelection();
        QVERIFY(ctrl.selectedIds().isEmpty());
        ctrl.scanCleanTargets();
        QVERIFY(ctrl.selectedIds().isEmpty());
        ctrl.setTargetSelected(QStringLiteral("mock_gradle"), true);
        QCOMPARE(ctrl.selectedIds(), QVariantList{QStringLiteral("mock_gradle")});
    }

    void mockModeControllerPopulatesAllModels()
    {
        TuneController mockCtrl(true, true);
        QVERIFY(mockCtrl.mockMode());
        QVERIFY(!mockCtrl.system().value(QStringLiteral("hostname")).toString().isEmpty());
        QVERIFY(!mockCtrl.memoryBreakdown().value(QStringLiteral("totalText")).toString().isEmpty());
        QVERIFY(!mockCtrl.physicalDisks().isEmpty());
        QVERIFY(!mockCtrl.pciDevices().isEmpty());
        QVERIFY(!mockCtrl.usbDevices().isEmpty());
        QCOMPARE(mockCtrl.boostProfiles().size(), 4);
        // Mock snapshot builds real health checks, with the two sample issues
        int issues = 0;
        for (const QVariant &v : mockCtrl.healthChecks()) {
            issues += v.toMap().value(QStringLiteral("healthy")).toBool() ? 0 : 1;
        }
        QCOMPARE(issues, 2);
        QVERIFY(mockCtrl.system().value(QStringLiteral("healthScore")).toInt() < 100);

        mockCtrl.refreshProcesses(QStringLiteral("rss"));
        QVERIFY(!mockCtrl.processes().isEmpty());

        mockCtrl.scanIntegrity();
        QVERIFY(!mockCtrl.brokenEntries().isEmpty());

        QVERIFY(mockCtrl.osActiveChangeCount() >= 1);
        mockCtrl.revertAllOsChanges();
        QCOMPARE(mockCtrl.osActiveChangeCount(), 0);
    }
};

QTEST_MAIN(AppTest)
#include "apptest.moc"
