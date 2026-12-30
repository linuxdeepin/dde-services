// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "lidswitchhandler.h"
#include "idle/idlewatcher.h"
#include "powerconfig.h"
#include "powermanager.h"
#include "../powerconstants.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDebug>
#include <QLoggingCategory>
#include <QTimer>

#include <unistd.h>

Q_DECLARE_LOGGING_CATEGORY(logPowerSession)

using namespace PowerDBus;

namespace {

bool hasRemoteDesktopSleepBlock()
{
    const QString sessionId = qEnvironmentVariable("XDG_SESSION_ID");
    if (sessionId.isEmpty())
        return false;

    const auto bus = QDBusConnection::systemBus();
    QDBusInterface login(kLogin1Service, kLogin1Path, kLogin1Manager, bus);
    const QDBusReply<QDBusObjectPath> sessionPath = login.call(QStringLiteral("GetSession"), sessionId);
    if (!sessionPath.isValid())
        return false;

    QDBusInterface session(kLogin1Service, sessionPath.value().path(), kLogin1Session, bus);
    if (!session.property("Remote").toBool()
        || session.property("Type").toString() != QLatin1String("x11"))
        return false;

    const QDBusMessage reply = login.call(QStringLiteral("ListInhibitors"));
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty())
        return false;

    const QDBusArgument inhibitors = reply.arguments().constFirst().value<QDBusArgument>();
    bool blocked = false;
    inhibitors.beginArray();
    while (!blocked && !inhibitors.atEnd()) {
        QString what, who, why, mode;
        uint uid = 0, pid = 0;
        inhibitors.beginStructure();
        inhibitors >> what >> who >> why >> mode >> uid >> pid;
        inhibitors.endStructure();
        blocked = uid == getuid()
                  && who == QLatin1String("deepin-remote-desktop")
                  && mode == QLatin1String("block")
                  && what.split(QLatin1Char(':')).contains(QStringLiteral("sleep"));
    }
    inhibitors.endArray();
    return blocked;
}

} // namespace

LidSwitchHandler::LidSwitchHandler(PowerManager *manager, QObject *parent)
    : QObject(parent), m_manager(manager)
{
    m_debounce = new QTimer(this);
    m_debounce->setSingleShot(true);
    m_debounce->setInterval(1500);

    connect(m_debounce, &QTimer::timeout, this, [this]() {
        doLidStateChanged(m_pendingOpen);
    });

    auto bus = QDBusConnection::systemBus();
    bus.connect(kService, kPath, kInterface, "LidClosed",
                this, SLOT(onLidClosed()));
    bus.connect(kService, kPath, kInterface, "LidOpened",
                this, SLOT(onLidOpened()));
}

void LidSwitchHandler::onLidClosed()
{
    if (!m_manager || !m_manager->isSessionActive())
        return;
    qDebug(logPowerSession) << "Lid closed";
    m_pendingOpen = false;
    m_debounce->start();
}

void LidSwitchHandler::onLidOpened()
{
    if (!m_manager || !m_manager->isSessionActive())
        return;
    qDebug(logPowerSession) << "Lid opened";
    m_pendingOpen = true;
    m_debounce->start();
}

void LidSwitchHandler::doLidStateChanged(bool opened)
{
    if (!m_manager)
        return;

    if (!opened) {
        // 合盖
        m_manager->SetPrepareSuspend(PS_LidClose);
        const bool onBattery = m_manager->onBattery();
        const bool docked = m_manager->docked();
        const int32_t action = PowerDConfig::lidSwitchClosedAction(
            onBattery, docked,
            m_manager->batteryLidClosedAction(),
            m_manager->linePowerLidClosedAction());
        qDebug(logPowerSession) << "Lid closed, onBattery=" << onBattery
                                << "docked=" << docked << "action=" << action;

        switch (action) {
        case PA_Shutdown:
            m_manager->doShutdown();
            break;
        case PA_Suspend:
            if (m_manager->useWayland())
                m_manager->doSuspend();
            else
                m_manager->doSuspendByFront();
            break;
        case PA_Hibernate:
            m_manager->doHibernate();
            break;
        case PA_TurnOffScreen:
            m_manager->doTurnOffScreen();
            break;
        case PA_DoNothing:
            return;
        default:
            break;
        }

        if (action != PA_TurnOffScreen) {
            // Keep ShutdownFront's inhibitor warning visible in the remote desktop.
            const bool skipBlackScreen = action == PA_Suspend && !m_manager->useWayland()
                                         && hasRemoteDesktopSleepBlock();
            if (!skipBlackScreen)
                m_manager->setBlackScreenActive(true);
        }
    } else {
        if (m_manager->useWayland())
            m_manager->SetPrepareSuspend(PS_Finish);

        if (auto *iw = m_manager->idleWatcher())
            iw->simulateActivity();

        m_manager->setBlackScreenActive(false);
        m_manager->setDPMSModeOn();
    }
}
