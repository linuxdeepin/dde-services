// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#pragma once

#include "qwayland-treeland-output-manager-unstable-v2.h"
#include "qwayland-treeland-output-uuid-unstable-v1.h"
#include "qwayland-wlr-output-power-management-unstable-v1.h"
#include "screencontroller.h"

#include <QHash>
#include <QObject>
#include <QVariantAnimation>
#include <QVector>
#include <QWaylandClientExtension>

#include <memory>
#include <vector>

struct wl_display;
struct wl_output;

class OutputPower : public QObject, public QtWayland::zwlr_output_power_v1
{
    Q_OBJECT
public:
    explicit OutputPower(::zwlr_output_power_v1 *obj);
    ~OutputPower() override;
Q_SIGNALS:
    void modeChanged(uint32_t mode);

protected:
    void zwlr_output_power_v1_mode(uint32_t mode) override;
    void zwlr_output_power_v1_failed() override;
};

class OutputPowerManager : public QWaylandClientExtensionTemplate<OutputPowerManager>,
                           public QtWayland::zwlr_output_power_manager_v1
{
    Q_OBJECT
public:
    OutputPowerManager();
    ~OutputPowerManager() override;
    void instantiate();
    std::unique_ptr<OutputPower> getOutputPower(wl_output *output);
};

class OutputPictureControl : public QObject, public QtWayland::treeland_output_picture_control_v2
{
    Q_OBJECT
public:
    explicit OutputPictureControl(::treeland_output_picture_control_v2 *obj);
    ~OutputPictureControl() override;

    // -1.0 until the compositor reports the brightness of the output.
    double currentBrightness() const { return m_brightness; }

Q_SIGNALS:
    void brightnessChanged(double value);
    // The output left the desktop. The object is dead from here on.
    void invalidated();

protected:
    void treeland_output_picture_control_v2_brightness(wl_fixed_t brightness) override;
    void treeland_output_picture_control_v2_color_temperature(uint32_t temperature) override;
    void treeland_output_picture_control_v2_result(uint32_t result) override;

private:
    double m_brightness = -1.0;
};

// The compositor sends the uuid once, right after the object is created.
class OutputUuid : public QObject, public QtWayland::treeland_output_uuid_v1
{
    Q_OBJECT
public:
    explicit OutputUuid(::treeland_output_uuid_v1 *obj);
    ~OutputUuid() override;

Q_SIGNALS:
    void uuidReceived(const QString &uuid);

protected:
    void treeland_output_uuid_v1_uuid(const QString &uuid) override;
};

class OutputUuidManager : public QWaylandClientExtensionTemplate<OutputUuidManager>,
                          public QtWayland::treeland_output_uuid_manager_v1
{
    Q_OBJECT
public:
    OutputUuidManager();
    ~OutputUuidManager() override;
    void instantiate();
    std::unique_ptr<OutputUuid> getOutputUuid(wl_output *output);
};

class TreeLandOutputMgr : public QWaylandClientExtensionTemplate<TreeLandOutputMgr>,
                          public QtWayland::treeland_output_manager_v2
{
    Q_OBJECT
public:
    TreeLandOutputMgr();
    ~TreeLandOutputMgr() override;
    void instantiate();
    std::unique_ptr<OutputPictureControl> getPictureControl(const QString &uuid);
};

class WaylandScreenController : public ScreenController
{
    Q_OBJECT
public:
    struct Output
    {
        uint32_t registryName = 0;
        wl_output *wlOutput = nullptr;
        std::unique_ptr<OutputPower> power;
        std::unique_ptr<OutputUuid> uuid;
        std::unique_ptr<OutputPictureControl> pictureControl;
        uint32_t currentMode = 1;
        QString uuidText;
    };

    explicit WaylandScreenController(QObject *parent = nullptr);
    ~WaylandScreenController() override;

    bool isValid() const override { return m_valid; }

    int outputCount() const override { return int(m_outputs.size()); }

    Mode mode(int index) const override;
    void setMode(int index, Mode m) override;

    bool supportsBrightness() const override { return m_brightnessAvailable; }

    double brightness(int index) const override;
    void setBrightness(int index, double value) override;
    QString outputIdentifier(int index) const override;

    wl_display *m_display = nullptr;
    wl_registry *m_registry = nullptr;
    std::unique_ptr<OutputPowerManager> m_manager;
    std::unique_ptr<TreeLandOutputMgr> m_treeLandMgr;
    std::unique_ptr<OutputUuidManager> m_uuidMgr;
    std::vector<Output> m_outputs;
    QHash<uint32_t, QVariantAnimation *> m_brightnessAnims;
    bool m_brightnessAvailable = false;

    void requestPictureControl(Output &out);

private:
    void createPictureControl(uint32_t registryName, const QString &uuid);
    void discoverOutputs();

    bool m_valid = false;
};
