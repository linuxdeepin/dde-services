// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "sessiondbusproxy.h"
#include "../powerconstants.h"

#include <QDBusConnection>
#include <QDBusArgument>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusReply>
#include <QDBusServiceWatcher>
#include <QDBusVariant>
#include <QDBusUnixFileDescriptor>

using namespace PowerDBus;

namespace {
constexpr auto kAmbientBrightnessService = "org.deepin.dde.AmbientBrightness1";
constexpr auto kAmbientBrightnessPath = "/org/deepin/dde/AmbientBrightness1";
constexpr auto kAmbientBrightnessInterface = "org.deepin.dde.AmbientBrightness1";

void asyncShutdownFrontCall(const QString &method)
{
    QDBusConnection::sessionBus().asyncCall(QDBusMessage::createMethodCall(
        kShutdownFront, kShutdownPath, kShutdownFront, method));
}
}

SessionDBusProxy::SessionDBusProxy(QObject *parent)
    : QObject(parent)
    , m_powerInter(new DDBusInterface(
          PowerDBus::kService, PowerDBus::kPath, PowerDBus::kInterface,
          QDBusConnection::systemBus(), this))
    , m_sessionManagerInter(new DDBusInterface(
          kSessionManager, kSessionPath, kSessionManager,
          QDBusConnection::sessionBus(), this))
    , m_login1Inter(new DDBusInterface(
          kLogin1Service, kLogin1Path, kLogin1Manager,
          QDBusConnection::systemBus(), this))
    , m_displayInter(new DDBusInterface(
          kDisplay, kDisplayPath, kDisplay,
          QDBusConnection::sessionBus(), nullptr))
    , m_notificationsInter(new DDBusInterface(
          kNotifications, kNotificationsPath, kNotifications,
          QDBusConnection::sessionBus(), this))
    , m_sessionWatcherInter(new DDBusInterface(
          kSessionWatcher, kSessionWatcherPath, kSessionWatcher,
          QDBusConnection::sessionBus(), this))
    , m_calendarInter(new DDBusInterface(
          kCalendarService, kCalendarPath, kCalendarIface,
          QDBusConnection::sessionBus(), this))
    , m_timedateInter(new DDBusInterface(
          "org.deepin.dde.Timedate1", "/org/deepin/dde/Timedate1",
          "org.deepin.dde.Timedate1", QDBusConnection::sessionBus(), this))
    , m_freedesktopDBusInter(new DDBusInterface(
          kFreedesktopDBus, kFreedesktopPath, kFreedesktopDBus,
          QDBusConnection::systemBus(), this))
    , m_ambientBrightnessInter(new DDBusInterface(
          kAmbientBrightnessService, kAmbientBrightnessPath, kAmbientBrightnessInterface,
          QDBusConnection::sessionBus(), this))
{
    m_displayInter->setParent(this);

    // DDBusInterface introspects synchronously when the service appears. The
    // screensaver reads Power1 during startup, so that would make both wait.
    // Subscribe explicitly and use raw asynchronous calls on this path.
    connect(this, &SessionDBusProxy::lockScreenAtAwakeChanged, this,
            [this](bool value) { m_lockScreenAtAwake = value; });
    connect(this, &SessionDBusProxy::isRunningChanged, this,
            [this](bool value) { m_screensaverRunning = value; });
    auto bus = QDBusConnection::sessionBus();
    bus.connect(kScreensaver, kScreensaverPath,
                QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("PropertiesChanged"),
                this, SLOT(handleScreensaverPropertiesChanged(QString,QVariantMap,QStringList)));
    bus.connect(kScreensaver, kScreensaverPath, kScreensaver, QStringLiteral("lockScreenAtAwakeChanged"),
                this, SIGNAL(lockScreenAtAwakeChanged(bool)));
    bus.connect(kScreensaver, kScreensaverPath, kScreensaver, QStringLiteral("isRunningChanged"),
                this, SIGNAL(isRunningChanged(bool)));
    auto *screensaverWatcher = new QDBusServiceWatcher(kScreensaver, bus,
        QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(screensaverWatcher, &QDBusServiceWatcher::serviceOwnerChanged, this,
            [this](const QString &, const QString &, const QString &newOwner) {
        ++m_screensaverGeneration;
        if (newOwner.isEmpty()) {
            // Service gone: nothing can be running.
            setScreensaverRunning(false);
            return;
        }
        refreshScreensaverProperties();
    });
    refreshScreensaverProperties();

    QDBusConnection::sessionBus().connect(
        m_notificationsInter->service(), m_notificationsInter->path(),
        m_notificationsInter->interface(),
        "ActionInvoked", this, SIGNAL(notifyActionInvoked(uint,QString)));

    QDBusConnection::sessionBus().connect(
        m_timedateInter->service(), m_timedateInter->path(),
        m_timedateInter->interface(),
        "TimeUpdate", this, SIGNAL(timeUpdate()));

    QDBusConnection::systemBus().connect(
        m_freedesktopDBusInter->service(), m_freedesktopDBusInter->path(),
        m_freedesktopDBusInter->interface(),
        "NameOwnerChanged", this, SIGNAL(login1OwnerChanged(QString,QString,QString)));

    QDBusConnection::sessionBus().connect(
        kAmbientBrightnessService, kAmbientBrightnessPath,
        QStringLiteral("org.freedesktop.DBus.Properties"),
        QStringLiteral("PropertiesChanged"), this,
        SIGNAL(ambientBrightnessPropertiesChanged(QString,QVariantMap,QStringList)));

    QDBusConnection::sessionBus().connect(
        kDisplay, kDisplayPath, QStringLiteral("org.freedesktop.DBus.Properties"),
        QStringLiteral("PropertiesChanged"), this,
        SLOT(handleDisplayPropertiesChanged(QString,QVariantMap,QStringList)));

}

bool SessionDBusProxy::onBattery() const
{
    return m_powerInter->property("OnBattery").toBool();
}

bool SessionDBusProxy::hasLidSwitch() const
{
    return m_powerInter->property("HasLidSwitch").toBool();
}

bool SessionDBusProxy::hasBattery() const
{
    return m_powerInter->property("HasBattery").toBool();
}

double SessionDBusProxy::batteryPercentage() const
{
    return m_powerInter->property("BatteryPercentage").toDouble();
}

uint SessionDBusProxy::batteryStatus() const
{
    return m_powerInter->property("BatteryStatus").toUInt();
}

quint64 SessionDBusProxy::batteryTimeToEmpty() const
{
    return m_powerInter->property("BatteryTimeToEmpty").toULongLong();
}

bool SessionDBusProxy::isHighPerformanceSupported() const
{
    return m_powerInter->property("IsHighPerformanceSupported").toBool();
}

bool SessionDBusProxy::powerSavingModeEnabled() const
{
    return m_powerInter->property("PowerSavingModeEnabled").toBool();
}

uint SessionDBusProxy::powerSavingModeBrightnessDropPercent() const
{
    return m_powerInter->property("PowerSavingModeBrightnessDropPercent").toUInt();
}

QString SessionDBusProxy::powerSavingModeBrightnessData() const
{
    return m_powerInter->property("PowerSavingModeBrightnessData").toString();
}

void SessionDBusProxy::setPowerSavingModeBrightnessData(const QString &value)
{
    m_powerInter->setProperty("PowerSavingModeBrightnessData", value);
}
void SessionDBusProxy::handleDisplayPropertiesChanged(const QString &interface,
                                                       const QVariantMap &changed,
                                                       const QStringList &)
{
    if (interface == QLatin1String(kDisplay)
        && changed.contains(QStringLiteral("Brightness")))
        Q_EMIT BrightnessChanged(
            qdbus_cast<QMap<QString, double>>(changed.value(QStringLiteral("Brightness"))));
}



void SessionDBusProxy::setShortIdleState(bool state)
{
    m_powerInter->asyncCall("SetShortIdleState", state);
}

void SessionDBusProxy::setIdleState(bool state)
{
    m_powerInter->asyncCall("SetIdleState", state);
}

void SessionDBusProxy::setScreenState(bool state)
{
    m_powerInter->asyncCall("SetScreenState", state);
}

void SessionDBusProxy::refreshBatteries()
{
    m_powerInter->asyncCall("RefreshBatteries");
}

void SessionDBusProxy::refreshMains()
{
    m_powerInter->asyncCall("RefreshMains");
}

bool SessionDBusProxy::sessionActive() const
{
    return m_sessionWatcherInter->property("IsActive").toBool();
}

bool SessionDBusProxy::docked() const
{
    return m_login1Inter->property("Docked").toBool();
}

bool SessionDBusProxy::sessionLocked() const
{
    return m_sessionManagerInter->property("Locked").toBool();
}

bool SessionDBusProxy::lockScreenAtAwake() const
{
    return m_lockScreenAtAwake;
}

bool SessionDBusProxy::screensaverRunning() const
{
    return m_screensaverRunning;
}

void SessionDBusProxy::setScreensaverRunning(bool running)
{
    if (m_screensaverRunning == running)
        return;
    m_screensaverRunning = running;
    Q_EMIT isRunningChanged(running);
}

void SessionDBusProxy::refreshScreensaverProperties()
{
    QDBusMessage msg = QDBusMessage::createMethodCall(
        kScreensaver, kScreensaverPath,
        QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("GetAll"));
    msg.setArguments({QLatin1String(kScreensaver)});

    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this, generation = m_screensaverGeneration](QDBusPendingCallWatcher *finishedWatcher) {
        const QDBusPendingReply<QVariantMap> reply = *finishedWatcher;
        finishedWatcher->deleteLater();
        if (reply.isError() || generation != m_screensaverGeneration)
            return;
        handleScreensaverPropertiesChanged(QLatin1String(kScreensaver), reply.value(), {});
    });
}

void SessionDBusProxy::handleScreensaverPropertiesChanged(const QString &interface,
                                                         const QVariantMap &changed,
                                                         const QStringList &invalidated)
{
    if (interface != QLatin1String(kScreensaver))
        return;
    if (changed.contains(QStringLiteral("lockScreenAtAwake"))) {
        const bool value = changed.value(QStringLiteral("lockScreenAtAwake")).toBool();
        if (m_lockScreenAtAwake != value) {
            m_lockScreenAtAwake = value;
            Q_EMIT lockScreenAtAwakeChanged(value);
        }
    }
    if (changed.contains(QStringLiteral("isRunning")))
        setScreensaverRunning(changed.value(QStringLiteral("isRunning")).toBool());
    if (invalidated.contains(QStringLiteral("lockScreenAtAwake"))
        || invalidated.contains(QStringLiteral("isRunning")))
        refreshScreensaverProperties();
}

void SessionDBusProxy::startScreenSaver()
{
    QDBusConnection::sessionBus().asyncCall(QDBusMessage::createMethodCall(
        kScreensaver, kScreensaverPath, kScreensaver, QStringLiteral("Start")));
}

void SessionDBusProxy::stopScreenSaver()
{
    QDBusConnection::sessionBus().asyncCall(QDBusMessage::createMethodCall(
        kScreensaver, kScreensaverPath, kScreensaver, QStringLiteral("Stop")));
}

void SessionDBusProxy::requestSuspend()
{
    m_sessionManagerInter->asyncCall("RequestSuspend");
}

void SessionDBusProxy::requestShutdown()
{
    m_sessionManagerInter->asyncCall("RequestShutdown");
}

void SessionDBusProxy::requestHibernate()
{
    m_sessionManagerInter->asyncCall("RequestHibernate");
}

bool SessionDBusProxy::canSuspend()
{
    QDBusReply<bool> r = m_sessionManagerInter->call("CanSuspend");
    return r.isValid() && r.value();
}

bool SessionDBusProxy::canHibernate()
{
    QDBusReply<bool> r = m_sessionManagerInter->call("CanHibernate");
    return r.isValid() && r.value();
}

void SessionDBusProxy::requestSuspendByFront()
{
    // Raw messages only: a DDBusInterface call resolves the remote meta object
    // with a blocking Introspect, which deadlocks while the front-end is busy.
    asyncShutdownFrontCall(QStringLiteral("Suspend"));
}

void SessionDBusProxy::requestHibernateByFront()
{
    asyncShutdownFrontCall(QStringLiteral("Hibernate"));
}

void SessionDBusProxy::requestShutdownByFront()
{
    asyncShutdownFrontCall(QStringLiteral("Shutdown"));
}

void SessionDBusProxy::showLockAuth(bool autoStart)
{
    // LockFront's handler reads Power1 properties (SleepLock) synchronously. A
    // blocking call here parks the Power1 main thread until the 25s D-Bus
    // timeout, which in turn delays whatever triggered the lock (screen-off).
    QDBusMessage msg = QDBusMessage::createMethodCall(
        kLockFront, kLockFrontPath, kLockFront, QStringLiteral("ShowAuth"));
    msg << autoStart;
    QDBusConnection::sessionBus().asyncCall(msg);
}

void SessionDBusProxy::lockSession(const QString &sessionId)
{
    QDBusReply<void> r = m_login1Inter->call("LockSession", sessionId);
    if (!r.isValid())
        qWarning("[Proxy] LockSession(%s) failed: %s", qPrintable(sessionId), qPrintable(r.error().message()));
}

QDBusUnixFileDescriptor SessionDBusProxy::inhibit(const QString &what, const QString &who,
                                                   const QString &why, const QString &mode)
{
    QDBusReply<QDBusUnixFileDescriptor> r = m_login1Inter->call("Inhibit", what, who, why, mode);
    if (r.isValid())
        return r.value();
    qWarning("[Proxy] Inhibit failed: %s", qPrintable(r.error().message()));
    return {};
}

QDBusMessage SessionDBusProxy::inhibitors() const
{
    return m_login1Inter->call(QStringLiteral("ListInhibitors"));
}

QDBusMessage SessionDBusProxy::listSessions() const
{
    return m_login1Inter->call(QStringLiteral("ListSessions"));
}

void SessionDBusProxy::setBlackScreenActive(bool active)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(
        kBlackScreen, kBlackScreenPath, kBlackScreen, QStringLiteral("setActive"));
    msg << active;
    QDBusConnection::sessionBus().asyncCall(msg);

    QDBusInterface kwin(QStringLiteral("org.kde.KWin"), QStringLiteral("/BlackScreen"),
                        QStringLiteral("org.kde.kwin.BlackScreen"),
                        QDBusConnection::sessionBus());
    kwin.asyncCall(QStringLiteral("setActive"), active);
}

QMap<QString, double> SessionDBusProxy::brightness() const
{
    QDBusInterface properties(kDisplay, kDisplayPath,
                              QStringLiteral("org.freedesktop.DBus.Properties"),
                              QDBusConnection::sessionBus());
    const QDBusReply<QDBusVariant> reply = properties.call(
        QStringLiteral("Get"), QString::fromLatin1(kDisplay),
        QStringLiteral("Brightness"));
    return reply.isValid()
        ? qdbus_cast<QMap<QString, double>>(reply.value().variant())
        : QMap<QString, double>();
}

void SessionDBusProxy::setBrightness(const QString &monitor, double value)
{
    m_displayInter->asyncCall("SetBrightness", monitor, value);
}

void SessionDBusProxy::setAndSaveBrightness(const QString &monitor, double value)
{
    m_displayInter->asyncCall("SetAndSaveBrightness", monitor, value);
}

void SessionDBusProxy::refreshBrightness()
{
    m_displayInter->asyncCall("RefreshBrightness");
}

bool SessionDBusProxy::ambientBrightnessSupported() const
{
    return m_ambientBrightnessInter->property("Supported").toBool();
}

bool SessionDBusProxy::ambientBrightnessEnabled() const
{
    return m_ambientBrightnessInter->property("Enabled").toBool();
}

uint SessionDBusProxy::notify(uint replaceId, const QString &appName, const QString &icon,
                              const QString &title, const QString &body,
                              const QStringList &actions, const QVariantMap &hints, int timeout)
{
    QDBusReply<uint> r = m_notificationsInter->call(
        "Notify", appName, replaceId, icon, title, body, actions, hints, timeout);
    return r.isValid() ? r.value() : 0;
}

void SessionDBusProxy::closeNotification(uint id)
{
    m_notificationsInter->asyncCall("CloseNotification", id);
}

QString SessionDBusProxy::getFestivalMonth(uint year, uint month)
{
    QDBusReply<QString> r = m_calendarInter->call("getFestivalMonth", year, month);
    return r.isValid() ? r.value() : QString();
}
