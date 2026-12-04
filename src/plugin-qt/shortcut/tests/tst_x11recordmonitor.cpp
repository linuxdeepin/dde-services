// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "backend/x11/modifierkeymonitor.h"

#include <QSignalSpy>
#include <QElapsedTimer>
#include <QProcess>
#include <QScopeGuard>
#include <QTest>

#include <X11/Xlib.h>
#include <X11/extensions/XTest.h>
#include <X11/keysym.h>

class TestX11RecordMonitor : public QObject
{
    Q_OBJECT

private slots:
    void recordsKeysDuringActiveGrab();
    void standaloneModifierTransportIsAvailable();
    void keymapRefreshDoesNotUseRecordDataConnection();
    void captureBoundaryDiscardsStoppedEvents();
    void xi2FallbackHandlesStandaloneModifier();
    void recordDisplayDisconnectStopsMonitor();
};

namespace {

void sendKey(Display *display, KeyCode keycode, bool pressed)
{
    XTestFakeKeyEvent(display, keycode, pressed ? True : False, CurrentTime);
}

}

void TestX11RecordMonitor::recordsKeysDuringActiveGrab()
{
    Display *display = XOpenDisplay(nullptr);
    if (!display)
        QSKIP("No X server is available");

    ModifierKeyMonitor monitor;
    if (!monitor.isAvailable()) {
        XCloseDisplay(display);
        QSKIP("X RECORD extension is unavailable");
    }
    if (!monitor.supportsGrabResilientEvents()) {
        XCloseDisplay(display);
        QSKIP("X RECORD extension is unavailable");
    }
    monitor.start();
    QTRY_VERIFY_WITH_TIMEOUT(monitor.isRunning(), 2000);

    QSignalSpy recordedSpy(&monitor, &ModifierKeyMonitor::keyEventRecorded);
    QSignalSpy modifierSpy(&monitor, &ModifierKeyMonitor::modifierKeyReleased);
    QVERIFY(recordedSpy.isValid());
    QVERIFY(modifierSpy.isValid());

    const Window root = DefaultRootWindow(display);
    QCOMPARE(XGrabKeyboard(display, root, False, GrabModeAsync, GrabModeAsync, CurrentTime),
             GrabSuccess);

    const KeyCode super = XKeysymToKeycode(display, XK_Super_L);
    const KeyCode control = XKeysymToKeycode(display, XK_Control_L);
    const KeyCode alt = XKeysymToKeycode(display, XK_Alt_L);
    const KeyCode a = XKeysymToKeycode(display, XK_A);
    QVERIFY(super != 0);
    QVERIFY(control != 0);
    QVERIFY(alt != 0);
    QVERIFY(a != 0);

    XTestFakeKeyEvent(display, super, True, CurrentTime);
    XTestFakeKeyEvent(display, super, False, CurrentTime);
    XTestFakeKeyEvent(display, control, True, CurrentTime);
    XTestFakeKeyEvent(display, alt, True, CurrentTime);
    XTestFakeKeyEvent(display, a, True, CurrentTime);
    XTestFakeKeyEvent(display, a, False, CurrentTime);
    XTestFakeKeyEvent(display, alt, False, CurrentTime);
    XTestFakeKeyEvent(display, control, False, CurrentTime);
    XFlush(display);

    QTRY_VERIFY2_WITH_TIMEOUT(recordedSpy.size() >= 8,
                             qPrintable(QStringLiteral("recorded events: %1").arg(recordedSpy.size())),
                             2000);
    QTRY_COMPARE_WITH_TIMEOUT(modifierSpy.size(), 1, 2000);

    XUngrabKeyboard(display, CurrentTime);
    XCloseDisplay(display);
}

void TestX11RecordMonitor::standaloneModifierTransportIsAvailable()
{
    Display *display = XOpenDisplay(nullptr);
    if (!display)
        QSKIP("No X server is available");

    ModifierKeyMonitor monitor;
    QVERIFY2(monitor.isAvailable(), "Neither X RECORD nor XInput2 is available");
    monitor.start();
    QTRY_VERIFY_WITH_TIMEOUT(monitor.isRunning(), 2000);

    QSignalSpy modifierSpy(&monitor, &ModifierKeyMonitor::modifierKeyReleased);
    QVERIFY(modifierSpy.isValid());
    const KeyCode super = XKeysymToKeycode(display, XK_Super_L);
    QVERIFY(super != 0);
    sendKey(display, super, true);
    sendKey(display, super, false);
    XSync(display, False);
    QTRY_COMPARE_WITH_TIMEOUT(modifierSpy.size(), 1, 2000);

    XCloseDisplay(display);
}

void TestX11RecordMonitor::xi2FallbackHandlesStandaloneModifier()
{
    Display *display = XOpenDisplay(nullptr);
    if (!display)
        QSKIP("No X server is available");

    ModifierKeyMonitor monitor(nullptr, false);
    QVERIFY2(monitor.isAvailable(), "XInput2 fallback is unavailable");
    QVERIFY(!monitor.supportsGrabResilientEvents());
    monitor.start();
    QVERIFY(monitor.isRunning());

    QSignalSpy modifierSpy(&monitor, &ModifierKeyMonitor::modifierKeyReleased);
    QVERIFY(modifierSpy.isValid());
    const KeyCode super = XKeysymToKeycode(display, XK_Super_L);
    QVERIFY(super != 0);
    sendKey(display, super, true);
    sendKey(display, super, false);
    XSync(display, False);
    QTRY_COMPARE_WITH_TIMEOUT(modifierSpy.size(), 1, 2000);

    XCloseDisplay(display);
}

void TestX11RecordMonitor::keymapRefreshDoesNotUseRecordDataConnection()
{
    ModifierKeyMonitor monitor;
    if (!monitor.isAvailable())
        QSKIP("X RECORD extension is unavailable");
    if (!monitor.supportsGrabResilientEvents())
        QSKIP("X RECORD extension is unavailable");
    monitor.start();
    QTRY_VERIFY_WITH_TIMEOUT(monitor.isRunning(), 2000);

    QElapsedTimer timer;
    timer.start();
    monitor.refreshKeyboardMapping();
    QVERIFY2(timer.elapsed() < 1000,
             "Keyboard mapping refresh blocked on the RECORD data connection");
}

void TestX11RecordMonitor::captureBoundaryDiscardsStoppedEvents()
{
    Display *display = XOpenDisplay(nullptr);
    if (!display)
        QSKIP("No X server is available");

    ModifierKeyMonitor monitor;
    if (!monitor.isAvailable()) {
        XCloseDisplay(display);
        QSKIP("X RECORD extension is unavailable");
    }
    if (!monitor.supportsGrabResilientEvents()) {
        XCloseDisplay(display);
        QSKIP("X RECORD extension is unavailable");
    }
    monitor.start();
    QTRY_VERIFY_WITH_TIMEOUT(monitor.isRunning(), 2000);

    QSignalSpy recordedSpy(&monitor, &ModifierKeyMonitor::keyEventRecorded);
    QVERIFY(recordedSpy.isValid());
    const KeyCode a = XKeysymToKeycode(display, XK_A);
    QVERIFY(a != 0);

    monitor.stop();
    sendKey(display, a, true);
    sendKey(display, a, false);
    XSync(display, False);

    // start() may be called before EndOfData arrives. It must wait for that
    // server-side boundary and start a new RECORD stream.
    monitor.start();
    QTRY_VERIFY_WITH_TIMEOUT(monitor.isRunning(), 2000);
    QTest::qWait(50);
    QCOMPARE(recordedSpy.size(), 0);

    sendKey(display, a, true);
    sendKey(display, a, false);
    XSync(display, False);
    QTRY_COMPARE_WITH_TIMEOUT(recordedSpy.size(), 2, 2000);

    XCloseDisplay(display);
}

void TestX11RecordMonitor::recordDisplayDisconnectStopsMonitor()
{
    QProcess server;
    server.start(QStringLiteral("Xvfb"), {QStringLiteral("-displayfd"), QStringLiteral("1"),
                                           QStringLiteral("-nolisten"), QStringLiteral("tcp"),
                                           QStringLiteral("+extension"), QStringLiteral("RECORD")});
    const auto stopServer = qScopeGuard([&] {
        if (server.state() != QProcess::NotRunning) {
            server.kill();
            server.waitForFinished();
        }
    });
    QVERIFY(server.waitForReadyRead());
    bool validDisplay = false;
    const int display = server.readLine().trimmed().toInt(&validDisplay);
    QVERIFY(validDisplay);
    const QByteArray previousDisplay = qgetenv("DISPLAY");
    const auto restoreDisplay = qScopeGuard([&] { qputenv("DISPLAY", previousDisplay); });
    qputenv("DISPLAY", ':' + QByteArray::number(display));

    ModifierKeyMonitor monitor;
    QVERIFY(monitor.supportsGrabResilientEvents());
    monitor.start();
    QTRY_VERIFY_WITH_TIMEOUT(monitor.isRunning(), 2000);

    server.terminate();
    QVERIFY(server.waitForFinished());
    QTRY_VERIFY_WITH_TIMEOUT(!monitor.isAvailable(), 2000);
    QVERIFY(!monitor.isRunning());
    QVERIFY(!monitor.supportsGrabResilientEvents());
}

QTEST_MAIN(TestX11RecordMonitor)

#include "tst_x11recordmonitor.moc"
