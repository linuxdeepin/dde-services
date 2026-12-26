// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "treelandbrightnesscontroller.h"

#include <QDebug>
#include <QDir>
#include <QEventLoop>
#include <QLockFile>
#include <QStandardPaths>
#include <QTimer>
#include <QGuiApplication>

#include <algorithm>
#include <utility>

namespace {

constexpr int BrightnessCommitTimeoutMs = 1000;
constexpr int BrightnessLockTimeoutMs = 1500;

} // namespace

namespace TreelandBrightnessPrivate {

TreelandPictureControl::TreelandPictureControl(struct ::treeland_output_picture_control_v2 *object)
    : QtWayland::treeland_output_picture_control_v2(object)
{
}

TreelandPictureControl::~TreelandPictureControl()
{
    if (isInitialized()) {
        destroy();
    }
}

bool TreelandPictureControl::hasBrightness() const
{
    return m_brightness >= 0.0;
}

double TreelandPictureControl::brightness() const
{
    return m_brightness;
}

double TreelandPictureControl::changeBrightness(bool raised)
{
    const double target = adjustedValue(m_brightness, raised);

    set_brightness(wl_fixed_from_double(target));
    commit();
    return target;
}

void TreelandPictureControl::setResultHandler(std::function<void(bool)> handler)
{
    m_resultHandler = std::move(handler);
}

void TreelandPictureControl::treeland_output_picture_control_v2_result(uint32_t result)
{
    if (m_resultHandler) {
        m_resultHandler(result == commit_result_success);
    }
}

void TreelandPictureControl::treeland_output_picture_control_v2_color_temperature(uint32_t)
{
}

void TreelandPictureControl::treeland_output_picture_control_v2_brightness(wl_fixed_t brightness)
{
    m_brightness = wl_fixed_to_double(brightness);
}

TreelandOutputUuid::TreelandOutputUuid(struct ::treeland_output_uuid_v1 *object)
    : QtWayland::treeland_output_uuid_v1(object)
{
}

TreelandOutputUuid::~TreelandOutputUuid()
{
    if (isInitialized()) {
        destroy();
    }
}

void TreelandOutputUuid::treeland_output_uuid_v1_uuid(const QString &uuid)
{
    m_uuid = uuid;
}

TreelandOutputUuidManager::TreelandOutputUuidManager(struct wl_registry *registry, uint32_t id, int version)
    : QtWayland::treeland_output_uuid_manager_v1(registry, id, version)
{
}

TreelandOutputUuidManager::~TreelandOutputUuidManager()
{
    if (isInitialized()) {
        destroy();
    }
}

std::unique_ptr<TreelandOutputUuid> TreelandOutputUuidManager::createOutputUuid(struct wl_output *output)
{
    if (!isInitialized() || !output) {
        return nullptr;
    }

    auto *object = get_uuid(output);
    if (!object) {
        return nullptr;
    }

    return std::make_unique<TreelandOutputUuid>(object);
}

TreelandOutputManager::TreelandOutputManager(struct wl_registry *registry, uint32_t id, int version)
    : QtWayland::treeland_output_manager_v2(registry, id, version)
{
}

TreelandOutputManager::~TreelandOutputManager()
{
    if (isInitialized()) {
        destroy();
    }
}

std::unique_ptr<TreelandPictureControl> TreelandOutputManager::createPictureControl(const QString &uuid)
{
    if (!isInitialized() || uuid.isEmpty()) {
        return nullptr;
    }

    auto *control = get_picture_control(uuid);
    if (!control) {
        return nullptr;
    }

    return std::make_unique<TreelandPictureControl>(control);
}

WaylandBrightnessSession::~WaylandBrightnessSession()
{
    for (auto &output : m_outputs) {
        output.pictureControl.reset();
        output.outputUuid.reset();
    }
    m_manager.reset();
    m_uuidManager.reset();

    for (auto &output : m_outputs) {
        if (output.wlOutput) {
            wl_output_destroy(output.wlOutput);
        }
    }
    m_outputs.clear();

    if (m_registry) {
        wl_registry_destroy(m_registry);
    }
}

bool WaylandBrightnessSession::changeBrightness(bool raised)
{
    auto *waylandApp = qGuiApp ? qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>() : nullptr;
    if (!waylandApp) {
        qWarning() << "TreelandBrightnessController: no QWaylandApplication";
        return false;
    }

    m_display = waylandApp->display();
    if (!m_display) {
        qWarning() << "TreelandBrightnessController: no wl_display";
        return false;
    }

    m_registry = wl_display_get_registry(m_display);
    if (!m_registry) {
        qWarning() << "TreelandBrightnessController: failed to get wl_registry";
        return false;
    }

    static const struct wl_registry_listener registryListener = {
        handleGlobal,
        handleGlobalRemove,
    };
    wl_registry_add_listener(m_registry, &registryListener, this);

    if (wl_display_roundtrip(m_display) < 0) {
        qWarning() << "TreelandBrightnessController: failed to discover Wayland globals";
        return false;
    }

    if (!m_manager) {
        qWarning() << "TreelandBrightnessController: treeland_output_manager_v2 is unavailable";
        return false;
    }

    if (!m_uuidManager) {
        qWarning() << "TreelandBrightnessController: treeland_output_uuid_manager_v1 is unavailable";
        return false;
    }

    // treeland_output_manager_v2 addresses outputs by uuid. The compositor
    // sends the uuid once after each uuid object is created.
    for (auto &output : m_outputs) {
        output.outputUuid = m_uuidManager->createOutputUuid(output.wlOutput);
    }
    if (wl_display_roundtrip(m_display) < 0) {
        qWarning() << "TreelandBrightnessController: failed to query output uuids";
        return false;
    }

    for (auto &output : m_outputs) {
        if (output.outputUuid) {
            output.pictureControl = m_manager->createPictureControl(output.outputUuid->uuid());
        }
    }

    // The protocol sends the current brightness once after each picture
    // control is created for an enabled output. For any other output it sends
    // an invalid_output result instead, and the control stays without a
    // brightness. A roundtrip makes those values available before
    // calculating the shortcut's relative adjustment.
    if (wl_display_roundtrip(m_display) < 0) {
        qWarning() << "TreelandBrightnessController: failed to query current brightness";
        return false;
    }

    int requestedCount = 0;
    for (auto &output : m_outputs) {
        if (!output.pictureControl || !output.pictureControl->hasBrightness()) {
            qWarning() << "TreelandBrightnessController: brightness unavailable for output"
                       << output.registryName;
            continue;
        }

        const double current = output.pictureControl->brightness();
        const double target = output.pictureControl->changeBrightness(raised);
        qDebug() << "TreelandBrightnessController: output" << output.registryName
                 << "brightness" << current << "->" << target;
        ++requestedCount;
    }

    if (requestedCount == 0) {
        qWarning() << "TreelandBrightnessController: no output supports brightness control";
        return false;
    }

    QEventLoop eventLoop;
    QTimer timeout;
    timeout.setSingleShot(true);

    int resultCount = 0;
    int successCount = 0;
    for (auto &output : m_outputs) {
        if (!output.pictureControl || !output.pictureControl->hasBrightness()) {
            continue;
        }

        output.pictureControl->setResultHandler([&eventLoop, &resultCount, &successCount, requestedCount](bool success) {
            ++resultCount;
            if (success) {
                ++successCount;
            }
            if (resultCount >= requestedCount) {
                eventLoop.quit();
            }
        });
    }

    const auto clearResultHandlers = [this] {
        for (auto &output : m_outputs) {
            if (output.pictureControl) {
                output.pictureControl->setResultHandler({});
            }
        }
    };

    QObject::connect(&timeout, &QTimer::timeout, &eventLoop, &QEventLoop::quit);

    // The compositor may finish applying output color asynchronously after a
    // wl_display sync callback. Flush explicitly, then keep processing events
    // until all result callbacks arrive or the timeout expires.
    // EAGAIN leaves requests buffered; Qt Wayland retries the flush while the
    // event loop below processes display events.
    if (wl_display_flush(m_display) < 0 && errno != EAGAIN) {
        qWarning() << "TreelandBrightnessController: failed to flush brightness requests";
        clearResultHandlers();
        return false;
    }
    timeout.start(BrightnessCommitTimeoutMs);
    eventLoop.exec();

    clearResultHandlers();

    if (resultCount < requestedCount) {
        qWarning() << "TreelandBrightnessController: timed out waiting for brightness results:"
                   << resultCount << "/" << requestedCount;
    }

    if (successCount == 0) {
        qWarning() << "TreelandBrightnessController: compositor rejected brightness changes";
        return false;
    }

    return true;
}

void WaylandBrightnessSession::handleGlobal(void *data, struct wl_registry *registry,
                                            uint32_t name, const char *interface,
                                            uint32_t)
{
    auto *session = static_cast<WaylandBrightnessSession *>(data);

    if (std::strcmp(interface, wl_output_interface.name) == 0) {
        auto *output = static_cast<struct wl_output *>(
                wl_registry_bind(registry, name, &wl_output_interface, 1));
        if (output) {
            session->m_outputs.push_back({name, output, nullptr, nullptr});
        }
        return;
    }

    if (std::strcmp(interface, treeland_output_manager_v2_interface.name) == 0
            && !session->m_manager) {
        session->m_manager = std::make_unique<TreelandOutputManager>(registry, name, 1);
        return;
    }

    if (std::strcmp(interface, treeland_output_uuid_manager_v1_interface.name) == 0
            && !session->m_uuidManager) {
        session->m_uuidManager = std::make_unique<TreelandOutputUuidManager>(registry, name, 1);
    }
}

void WaylandBrightnessSession::handleGlobalRemove(void *data, struct wl_registry *, uint32_t name)
{
    auto *session = static_cast<WaylandBrightnessSession *>(data);
    auto it = std::find_if(session->m_outputs.begin(), session->m_outputs.end(),
                           [name](const Output &output) {
                               return output.registryName == name;
                           });
    if (it == session->m_outputs.end()) {
        return;
    }

    it->pictureControl.reset();
    it->outputUuid.reset();
    if (it->wlOutput) {
        wl_output_destroy(it->wlOutput);
    }
    session->m_outputs.erase(it);
}

} // namespace TreelandBrightnessPrivate

bool TreelandBrightnessController::changeBrightness(bool raised)
{
    const QString runtimeDir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (runtimeDir.isEmpty()) {
        qWarning() << "TreelandBrightnessController: user runtime directory is unavailable";
        return false;
    }

    // Serialize cross-process brightness read-modify-write operations.
    QLockFile lock(QDir(runtimeDir).filePath(QStringLiteral("dde-shortcut-tool-display-brightness.lock")));
    if (!lock.tryLock(BrightnessLockTimeoutMs)) {
        qWarning() << "TreelandBrightnessController: timed out waiting for another brightness operation";
        return false;
    }

    TreelandBrightnessPrivate::WaylandBrightnessSession session;
    return session.changeBrightness(raised);
}
