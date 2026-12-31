// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "screencontroller_wl.h"

#include <wayland-client.h>

#include <QDebug>
#include <QGuiApplication>
#include <QLoggingCategory>
#include <QTimer>

#include <algorithm>

Q_DECLARE_LOGGING_CATEGORY(logPowerSession)

OutputPower::OutputPower(::zwlr_output_power_v1 *obj)
    : QtWayland::zwlr_output_power_v1(obj)
{
}

OutputPower::~OutputPower()
{
    destroy();
}

void OutputPower::zwlr_output_power_v1_mode(uint32_t mode)
{
    Q_EMIT modeChanged(mode);
}

void OutputPower::zwlr_output_power_v1_failed() { }

OutputPowerManager::OutputPowerManager()
    : QWaylandClientExtensionTemplate<OutputPowerManager>(1)
{
}

OutputPowerManager::~OutputPowerManager()
{
    if (isInitialized())
        destroy();
}

void OutputPowerManager::instantiate()
{
    initialize();
}

std::unique_ptr<OutputPower> OutputPowerManager::getOutputPower(wl_output *output)
{
    if (!isInitialized() || !output)
        return nullptr;

    auto *raw = get_output_power(output);
    if (!raw)
        return nullptr;

    return std::make_unique<OutputPower>(raw);
}

OutputPictureControl::OutputPictureControl(::treeland_output_picture_control_v2 *obj)
    : QtWayland::treeland_output_picture_control_v2(obj)
{
}

OutputPictureControl::~OutputPictureControl()
{
    destroy();
}

void OutputPictureControl::treeland_output_picture_control_v2_brightness(wl_fixed_t brightness)
{
    m_brightness = wl_fixed_to_double(brightness);
    Q_EMIT brightnessChanged(m_brightness);
}

void OutputPictureControl::treeland_output_picture_control_v2_color_temperature(uint32_t) { }

void OutputPictureControl::treeland_output_picture_control_v2_result(uint32_t result)
{
    if (result == commit_result_success)
        return;

    qWarning(logPowerSession) << "[Power::WL] brightness request rejected, result=" << result;
    if (result == commit_result_invalid_output)
        Q_EMIT invalidated();
}

OutputUuid::OutputUuid(::treeland_output_uuid_v1 *obj)
    : QtWayland::treeland_output_uuid_v1(obj)
{
}

OutputUuid::~OutputUuid()
{
    destroy();
}

void OutputUuid::treeland_output_uuid_v1_uuid(const QString &uuid)
{
    Q_EMIT uuidReceived(uuid);
}

OutputUuidManager::OutputUuidManager()
    : QWaylandClientExtensionTemplate<OutputUuidManager>(1)
{
}

OutputUuidManager::~OutputUuidManager()
{
    if (isInitialized())
        destroy();
}

void OutputUuidManager::instantiate()
{
    initialize();
}

std::unique_ptr<OutputUuid> OutputUuidManager::getOutputUuid(wl_output *output)
{
    if (!isInitialized() || !output)
        return nullptr;

    auto *raw = get_uuid(output);
    if (!raw)
        return nullptr;

    return std::make_unique<OutputUuid>(raw);
}

TreeLandOutputMgr::TreeLandOutputMgr()
    : QWaylandClientExtensionTemplate<TreeLandOutputMgr>(1)
{
}

TreeLandOutputMgr::~TreeLandOutputMgr()
{
    if (isInitialized())
        destroy();
}

void TreeLandOutputMgr::instantiate()
{
    initialize();
}

std::unique_ptr<OutputPictureControl> TreeLandOutputMgr::getPictureControl(const QString &uuid)
{
    if (!isInitialized() || uuid.isEmpty())
        return nullptr;

    auto *raw = get_picture_control(uuid);
    if (!raw)
        return nullptr;

    return std::make_unique<OutputPictureControl>(raw);
}

WaylandScreenController::WaylandScreenController(QObject *parent)
    : ScreenController(parent)
{
    auto *wlApp = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    if (!wlApp) {
        qWarning(logPowerSession) << "[Power::WL] Scrn: no QWaylandApplication";
        return;
    }

    m_display = wlApp->display();
    if (!m_display) {
        qWarning(logPowerSession) << "[Power::WL] Scrn: no wl_display";
        return;
    }

    m_manager.reset(new OutputPowerManager);
    m_manager->instantiate();
    if (!m_manager->isInitialized()) {
        qWarning(logPowerSession) << "[Power::WL] Scrn: manager init failed";
        return;
    }

    m_treeLandMgr.reset(new TreeLandOutputMgr);
    m_treeLandMgr->instantiate();
    m_uuidMgr.reset(new OutputUuidManager);
    m_uuidMgr->instantiate();
    if (m_treeLandMgr->isInitialized() && m_uuidMgr->isInitialized()) {
        wl_display_roundtrip(m_display);
        m_brightnessAvailable = true;
    } else {
        qWarning(logPowerSession) << "[Power::WL] Scrn: treeland brightness NOT available";
    }

    discoverOutputs();
    m_valid = true;
}

WaylandScreenController::~WaylandScreenController()
{
    for (auto *anim : m_brightnessAnims) {
        anim->stop();
        anim->deleteLater();
    }
    m_brightnessAnims.clear();
    for (auto &out : m_outputs) {
        if (out.wlOutput)
            wl_output_destroy(out.wlOutput);
    }
    m_outputs.clear();
    m_treeLandMgr.reset();
    m_uuidMgr.reset();
    m_manager.reset();
    if (m_registry)
        wl_registry_destroy(m_registry);
}

static void scOutputGlobal(void *data, wl_registry *r, uint32_t name, const char *iface, uint32_t)
{
    auto *sc = static_cast<WaylandScreenController *>(data);
    if (std::strcmp(iface, wl_output_interface.name) == 0) {
        auto *wlo = static_cast<wl_output *>(wl_registry_bind(r, name, &wl_output_interface, 1));
        WaylandScreenController::Output out;
        out.registryName = name;
        out.wlOutput = wlo;
        out.power = sc->m_manager->getOutputPower(wlo);
        if (out.power) {
            auto *pwr = out.power.get();
            QObject::connect(pwr, &OutputPower::modeChanged, sc, [sc, pwr](uint32_t m) {
                auto &outs = sc->m_outputs;
                for (int i = 0; i < int(outs.size()); ++i) {
                    if (outs[i].power.get() == pwr) {
                        outs[i].currentMode = m;
                        Q_EMIT sc->modeChanged(i,
                                               m == 0 ? ScreenController::Off
                                                      : ScreenController::On);
                        return;
                    }
                }
            });
        }
        sc->requestPictureControl(out);
        sc->m_outputs.push_back(std::move(out));
    }
}

static void scOutputRemove(void *data, wl_registry *, uint32_t name)
{
    auto *sc = static_cast<WaylandScreenController *>(data);
    auto &outs = sc->m_outputs;
    for (auto it = outs.begin(); it != outs.end(); ++it) {
        if (it->registryName == name) {
            if (it->power) {
                QObject::disconnect(it->power.get(), nullptr, sc, nullptr);
            }
            if (it->uuid) {
                QObject::disconnect(it->uuid.get(), nullptr, sc, nullptr);
            }
            if (it->pictureControl) {
                QObject::disconnect(it->pictureControl.get(), nullptr, sc, nullptr);
            }
            if (auto *anim = sc->m_brightnessAnims.take(it->registryName)) {
                anim->stop();
                anim->deleteLater();
            }
            if (it->wlOutput)
                wl_output_destroy(it->wlOutput);
            outs.erase(it);
            break;
        }
    }
}

static const wl_registry_listener kOutputListener = { scOutputGlobal, scOutputRemove };

// treeland_output_manager_v2 addresses outputs by uuid, so the picture control
// is created in two steps: ask for the uuid here, and for the control once the
// uuid arrives. No roundtrip: this also runs from the registry listener.
void WaylandScreenController::requestPictureControl(Output &out)
{
    if (!m_brightnessAvailable)
        return;

    out.uuid = m_uuidMgr->getOutputUuid(out.wlOutput);
    if (!out.uuid)
        return;

    connect(out.uuid.get(),
            &OutputUuid::uuidReceived,
            this,
            [this, registryName = out.registryName](const QString &uuid) {
                createPictureControl(registryName, uuid);
            });
}

void WaylandScreenController::createPictureControl(uint32_t registryName, const QString &uuid)
{
    const auto it =
        std::find_if(m_outputs.begin(), m_outputs.end(), [registryName](const Output &out) {
            return out.registryName == registryName;
        });
    if (it == m_outputs.end())
        return;

    it->pictureControl = m_treeLandMgr->getPictureControl(uuid);
    if (!it->pictureControl)
        return;

    auto *control = it->pictureControl.get();
    it->uuidText = uuid;
    connect(control, &OutputPictureControl::brightnessChanged, this, [this, control](double value) {
        for (int i = 0; i < int(m_outputs.size()); ++i) {
            if (m_outputs[i].pictureControl.get() == control) {
                Q_EMIT brightnessChanged(i, value);
                return;
            }
        }
    });
    // An invalid control never recovers. Drop it: an output that comes back to
    // the desktop is announced as a new wl_output and gets a new control.
    connect(control, &OutputPictureControl::invalidated, this, [this, control]() {
        for (auto &out : m_outputs) {
            if (out.pictureControl.get() == control) {
                out.pictureControl.release()->deleteLater();
                return;
            }
        }
    });
    wl_display_flush(m_display);
}

QString WaylandScreenController::outputIdentifier(int index) const
{
    if (index < 0 || size_t(index) >= m_outputs.size())
        return QString();

    const auto &out = m_outputs[size_t(index)];
    return out.uuidText.isEmpty() ? QString::number(index) : out.uuidText;
}

void WaylandScreenController::discoverOutputs()
{
    if (m_registry)
        wl_registry_destroy(m_registry);
    m_registry = wl_display_get_registry(m_display);
    wl_registry_add_listener(m_registry, &kOutputListener, this);
    // One roundtrip each for the outputs, their uuids and their brightness.
    wl_display_roundtrip(m_display);
    wl_display_roundtrip(m_display);
    wl_display_roundtrip(m_display);
}

ScreenController::Mode WaylandScreenController::mode(int index) const
{
    if (index < 0 || size_t(index) >= m_outputs.size())
        return On;

    return m_outputs[size_t(index)].currentMode == 0 ? Off : On;
}

void WaylandScreenController::setMode(int index, Mode m)
{
    if (index < 0 || size_t(index) >= m_outputs.size())
        return;
    auto &out = m_outputs[size_t(index)];
    uint32_t wm = m == Off ? 0 : 1;
    if (out.power) {
        out.power->set_mode(wm);
        wl_display_flush(m_display);
    }
    out.currentMode = wm;
    Q_EMIT modeChanged(index, m);
}

double WaylandScreenController::brightness(int index) const
{
    if (index < 0 || size_t(index) >= m_outputs.size()) {
        qWarning(logPowerSession) << "[Power::WL] brightness(" << index
                                  << "): out of range (total=" << int(m_outputs.size()) << ")";
        return -1.0;
    }
    auto &out = m_outputs[size_t(index)];
    if (out.pictureControl) {
        return out.pictureControl->currentBrightness();
    }
    return -1.0;
}

void WaylandScreenController::setBrightness(int index, double value)
{
    if (index < 0 || size_t(index) >= m_outputs.size()) {
        qWarning(logPowerSession) << "[Power::WL] setBrightness(" << index << ", " << value
                                  << "): out of range (total=" << int(m_outputs.size()) << ")";
        return;
    }

    auto &out = m_outputs[size_t(index)];
    if (!out.pictureControl) {
        qWarning(logPowerSession) << "[Power::WL] setBrightness(" << index << ", " << value
                                  << "): no picture control";
        return;
    }

    double current = out.pictureControl->currentBrightness();
    if (current < 0.0 || std::abs(current - value) < 0.5) {
        out.pictureControl->set_brightness(wl_fixed_from_double(value));
        out.pictureControl->commit();
        wl_display_flush(m_display);
        return;
    }

    if (auto *old = m_brightnessAnims.take(out.registryName)) {
        old->disconnect(this);
        old->stop();
        old->deleteLater();
    }

    auto *anim = new QVariantAnimation(this);
    anim->setDuration(400);
    anim->setStartValue(current);
    anim->setEndValue(value);
    anim->setEasingCurve(QEasingCurve::InOutCubic);

    auto regName = out.registryName;
    connect(anim, &QVariantAnimation::valueChanged, this, [this, regName](const QVariant &v) {
        auto &outs = m_outputs;
        for (int i = 0; i < int(outs.size()); ++i) {
            if (outs[i].registryName == regName) {
                if (outs[i].pictureControl) {
                    outs[i].pictureControl->set_brightness(wl_fixed_from_double(v.toDouble()));
                    outs[i].pictureControl->commit();
                    wl_display_flush(m_display);
                }
                return;
            }
        }
    });

    m_brightnessAnims[regName] = anim;
    anim->start();
}
