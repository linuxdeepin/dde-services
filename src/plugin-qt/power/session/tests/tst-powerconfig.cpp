// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "powerconfig.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

#include <memory>

using namespace PowerDConfig;
using Dtk::Core::DConfig;

class PowerConfigTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_directory.isValid());
        qputenv("DSG_DCONFIG_BACKEND_TYPE", "FileBackend");
        qputenv("DSG_DCONFIG_FILE_BACKEND_LOCAL_PREFIX", m_directory.path().toUtf8());
        qputenv("DSG_DATA_DIRS", "/usr/share/dsg");

        const QString metaDir = m_directory.path()
            + QStringLiteral("/usr/share/dsg/configs/") + QLatin1String(kAppId);
        QVERIFY(QDir().mkpath(metaDir));
        const QString source = QFINDTESTDATA("../../misc/org.deepin.dde.daemon.power.json");
        QVERIFY(!source.isEmpty());
        QVERIFY(QFile::copy(source, metaDir + QLatin1Char('/') + QLatin1String(kPowerName)
                                       + QStringLiteral(".json")));
    }

    void linePowerSleepDelay_data()
    {
        QTest::addColumn<bool>("isDesktop");
        QTest::addColumn<QVariant>("userValue");
        QTest::addColumn<int>("expected");

        QTest::newRow("desktop-default") << true << QVariant() << 0;
        QTest::newRow("desktop-custom") << true << QVariant(600) << 600;
        QTest::newRow("desktop-old-default-explicit") << true << QVariant(1800) << 1800;
        QTest::newRow("non-desktop-default") << false << QVariant() << 1800;
    }

    void linePowerSleepDelay()
    {
        QFETCH(bool, isDesktop);
        QFETCH(QVariant, userValue);
        QFETCH(int, expected);

        const QString key = QLatin1String(kLinePowerSleepDelay);

        std::unique_ptr<DConfig> config(DConfig::create(kAppId, kPowerName));
        QVERIFY(config && config->isValid());
        config->reset(key);
        if (userValue.isValid())
            config->setValue(key, userValue);

        QCOMPARE(valueForHardware(config.get(), key, isDesktop).toInt(), expected);
        QCOMPARE(config->isDefaultValue(key), !userValue.isValid());
        QCOMPARE(valueForHardware(config.get(), QLatin1String(kBatterySleepDelay), isDesktop).toInt(), 900);
    }

    void desktopDefaultSetting()
    {
        const QString key = QLatin1String(kLinePowerSleepDelay);

        std::unique_ptr<DConfig> config(DConfig::create(kAppId, kPowerName));
        QVERIFY(config && config->isValid());
        config->reset(key);
        QCOMPARE(valueForHardware(config.get(), key, true).toInt(), 0);
        QCOMPARE(valueForHardware(config.get(), key, false).toInt(), 1800);

        config->setValue(key, 600);
        QCOMPARE(valueForHardware(config.get(), key, true).toInt(), 600);

        config->reset(key);
        QCOMPARE(valueForHardware(config.get(), key, true).toInt(), 0);
    }

    void lidClosedActionDefaults()
    {
        std::unique_ptr<DConfig> config(DConfig::create(kAppId, kPowerName));
        QVERIFY(config && config->isValid());
        config->reset(kLinePowerLidClosedAction);
        config->reset(kBatteryLidClosedAction);
        QCOMPARE(config->value(QLatin1String(kLinePowerLidClosedAction)).toInt(), 5);
        QCOMPARE(config->value(QLatin1String(kBatteryLidClosedAction)).toInt(), 1);
    }

    void lidSwitchClosedAction_data()
    {
        QTest::addColumn<bool>("onBattery");
        QTest::addColumn<bool>("docked");
        QTest::addColumn<int>("expected");

        QTest::newRow("ac-undocked") << false << false << 5;
        QTest::newRow("ac-docked") << false << true << 5;
        QTest::newRow("battery-docked") << true << true << 5;
        QTest::newRow("battery-undocked") << true << false << 1;
    }

    void lidSwitchClosedAction()
    {
        QFETCH(bool, onBattery);
        QFETCH(bool, docked);
        QFETCH(int, expected);

        QCOMPARE(PowerDConfig::lidSwitchClosedAction(onBattery, docked, 1, 5), expected);
    }

private:
    QTemporaryDir m_directory;
};

QTEST_GUILESS_MAIN(PowerConfigTest)

#include "tst-powerconfig.moc"
