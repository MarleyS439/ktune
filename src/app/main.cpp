// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
#include "autopilot.h"
#include "tunecontroller.h"

#include <KAboutData>
#include <KColorSchemeManager>
#include <KCrash>
#include <KDBusService>
#include <KLocalizedQmlContext>
#include <KLocalizedString>
#include <QApplication>
#include <QCommandLineParser>
#include <QDialog>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QQmlApplicationEngine>
#include <QTimer>
#include <QQuickWindow>
#include <QQmlContext>
#include <QQuickStyle>
#include <QVBoxLayout>
#include <QWindow>
#include <iostream>
#include <qqml.h>

#ifndef KTUNE_VERSION
#define KTUNE_VERSION "1.0.0"
#endif

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    KLocalizedString::setApplicationDomain("ktune");
    QApplication::setWindowIcon(QIcon::fromTheme(QStringLiteral("io.github.marleys439.ktune"),
                                                 QIcon(QStringLiteral(":/icons/io.github.marleys439.ktune.svg"))));

    // Dedicated GUI askpass dialog invoked by `sudo -A` before single-instance KDBusService lock
    if (argc >= 2 && QString::fromLocal8Bit(argv[1]) == QLatin1String("--askpass")) {
        const QString prompt = (argc >= 3 && !QString::fromLocal8Bit(argv[2]).trimmed().isEmpty())
            ? QString::fromLocal8Bit(argv[2])
            : i18n("Enter your password to allow KTune to change the system:");

        QDialog dlg;
        dlg.setWindowTitle(i18n("KTune — Administrator password"));
        dlg.setWindowFlags(dlg.windowFlags() | Qt::WindowStaysOnTopHint);
        dlg.setMinimumWidth(430);
        auto *mainLay = new QVBoxLayout(&dlg);
        auto *hdrLay = new QHBoxLayout();
        auto *iconLbl = new QLabel(&dlg);
        iconLbl->setPixmap(QIcon::fromTheme(QStringLiteral("dialog-password")).pixmap(48, 48));
        auto *textLbl = new QLabel(prompt, &dlg);
        textLbl->setWordWrap(true);
        hdrLay->addWidget(iconLbl, 0, Qt::AlignTop);
        hdrLay->addWidget(textLbl, 1);
        mainLay->addLayout(hdrLay);

        auto *passEdit = new QLineEdit(&dlg);
        passEdit->setEchoMode(QLineEdit::Password);
        passEdit->setPlaceholderText(i18n("Password"));
        mainLay->addWidget(passEdit);

        auto *btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
        QObject::connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
        QObject::connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
        mainLay->addWidget(btns);
        passEdit->setFocus();
        dlg.show();
        dlg.raise();
        dlg.activateWindow();

        if (dlg.exec() == QDialog::Accepted) {
            std::cout << passEdit->text().toUtf8().constData() << std::endl;
            return 0;
        }
        return 1;
    }

    KAboutData about(QStringLiteral("ktune"),
                     i18n("KTune"),
                     QStringLiteral(KTUNE_VERSION),
                     i18n("Free up space, tune performance and fix what slows KDE Plasma down"),
                     KAboutLicense::Custom,
                     i18n("© 2026 MarleyS439"),
                     QString(),
                     QStringLiteral("https://github.com/MarleyS439/ktune"));
    about.setLicenseText(i18n("Proprietary software. You may download and use it for free, but not redistribute, modify or sell it.\n\n"
                              "Full terms: %1",
                              QStringLiteral("https://github.com/MarleyS439/ktune/blob/main/LICENSE")));
    about.setOrganizationDomain(QByteArrayLiteral("marleys439.github.io"));
    about.setDesktopFileName(QStringLiteral("io.github.marleys439.ktune"));
    KAboutData::setApplicationData(about);

    QCommandLineParser parser;
    about.setupCommandLine(&parser);
    QCommandLineOption autopilotOpt(QStringLiteral("autopilot"), i18n("Run the automatic cleanup once and exit."));
    QCommandLineOption mockOpt(QStringLiteral("mock"), i18n("Open with sample data, without changing the system."));
    parser.addOption(autopilotOpt);
    parser.addOption(mockOpt);
    parser.process(app);
    about.processCommandLine(&parser);

    if (parser.isSet(autopilotOpt)) {
        const QString summary = KTune::Autopilot::runMaintenancePass(true);
        QTextStream(stdout) << summary << Qt::endl;
        return 0;
    }

    KCrash::initialize();
    QApplication::setWindowIcon(QIcon::fromTheme(QStringLiteral("io.github.marleys439.ktune"),
                                                 QIcon(QStringLiteral(":/icons/io.github.marleys439.ktune.svg"))));
    KColorSchemeManager::instance();

    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE")) {
        QQuickStyle::setStyle(QStringLiteral("org.kde.desktop"));
    }

    // Screenshots for the documentation (see docs/README.md):
    // KTUNE_SCREENSHOT=out.png, optional KTUNE_SCREENSHOT_SECTION=storage/cleanup,
    // KTUNE_SCREENSHOT_SIZE=1152x720 and KTUNE_SCREENSHOT_DELAY=ms.
    const QString screenshotPath = qEnvironmentVariable("KTUNE_SCREENSHOT");
    KDBusService service(screenshotPath.isEmpty() ? KDBusService::Unique : KDBusService::Multiple);

    TuneController controller(true, parser.isSet(mockOpt));
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextObject(new KLocalizedQmlContext(&engine));
    qmlRegisterSingletonInstance("app.ktune.backend", 1, 0, "Tune", &controller);

    QObject::connect(&service, &KDBusService::activateRequested, &engine, [&engine](const QStringList &, const QString &) {
        if (!engine.rootObjects().isEmpty()) {
            if (auto *w = qobject_cast<QWindow *>(engine.rootObjects().first())) {
                w->raise();
                w->requestActivate();
            }
        }
    });

    engine.loadFromModule("app.ktune", "Main");
    if (engine.rootObjects().isEmpty()) {
        return 1;
    }

    if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first()); window && !screenshotPath.isEmpty()) {
        const QStringList size = qEnvironmentVariable("KTUNE_SCREENSHOT_SIZE", QStringLiteral("1152x720")).split(QLatin1Char('x'));
        window->resize(size.value(0).toInt(), size.value(1).toInt());
        const QString section = qEnvironmentVariable("KTUNE_SCREENSHOT_SECTION");
        if (!section.isEmpty()) {
            QMetaObject::invokeMethod(window, "openSection", Q_ARG(QVariant, section));
        }
        const int delay = qEnvironmentVariableIntValue("KTUNE_SCREENSHOT_DELAY");
        QTimer::singleShot(delay > 0 ? delay : 2500, window, [window, screenshotPath] {
            window->grabWindow().save(screenshotPath);
            QCoreApplication::quit();
        });
    }

    return app.exec();
}
