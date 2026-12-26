// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef TREELANDBRIGHTNESSCONTROLLER_H
#define TREELANDBRIGHTNESSCONTROLLER_H

#include "qwayland-treeland-output-manager-unstable-v2.h"
#include "qwayland-treeland-output-uuid-unstable-v1.h"

#include <QString>

#include <functional>
#include <memory>
#include <vector>

struct wl_display;
struct wl_output;
struct wl_registry;

class TreelandBrightnessController;

namespace TreelandBrightnessPrivate {

class TreelandPictureControl : public QtWayland::treeland_output_picture_control_v2
{
public:
    explicit TreelandPictureControl(struct ::treeland_output_picture_control_v2 *object);
    ~TreelandPictureControl() override;

    bool hasBrightness() const;
    double brightness() const;
    double changeBrightness(bool raised);
    void setResultHandler(std::function<void(bool)> handler);

    static constexpr double adjustedValue(double current, bool raised)
    {
        const double value = current + (raised ? BrightnessStep : -BrightnessStep);
        if (value < MinimumBrightness) {
            return MinimumBrightness;
        }
        if (value > MaximumBrightness) {
            return MaximumBrightness;
        }
        return value;
    }

protected:
    void treeland_output_picture_control_v2_result(uint32_t result) override;
    void treeland_output_picture_control_v2_color_temperature(uint32_t temperature) override;
    void treeland_output_picture_control_v2_brightness(wl_fixed_t brightness) override;

private:
    static constexpr double BrightnessStep = 5.0;
    static constexpr double MinimumBrightness = 10.0;
    static constexpr double MaximumBrightness = 100.0;

    double m_brightness = -1.0;
    std::function<void(bool)> m_resultHandler;
};

// The compositor sends the uuid once, right after the object is created.
class TreelandOutputUuid : public QtWayland::treeland_output_uuid_v1
{
public:
    explicit TreelandOutputUuid(struct ::treeland_output_uuid_v1 *object);
    ~TreelandOutputUuid() override;

    const QString &uuid() const { return m_uuid; }

protected:
    void treeland_output_uuid_v1_uuid(const QString &uuid) override;

private:
    QString m_uuid;
};

class TreelandOutputUuidManager : public QtWayland::treeland_output_uuid_manager_v1
{
public:
    TreelandOutputUuidManager(struct wl_registry *registry, uint32_t id, int version);
    ~TreelandOutputUuidManager() override;

    std::unique_ptr<TreelandOutputUuid> createOutputUuid(struct wl_output *output);
};

class TreelandOutputManager : public QtWayland::treeland_output_manager_v2
{
public:
    TreelandOutputManager(struct wl_registry *registry, uint32_t id, int version);
    ~TreelandOutputManager() override;

    std::unique_ptr<TreelandPictureControl> createPictureControl(const QString &uuid);
};

class WaylandBrightnessSession
{
    friend class ::TreelandBrightnessController;

private:
    WaylandBrightnessSession() = default;
    ~WaylandBrightnessSession();

    bool changeBrightness(bool raised);

    struct Output {
        uint32_t registryName = 0;
        struct wl_output *wlOutput = nullptr;
        std::unique_ptr<TreelandOutputUuid> outputUuid;
        std::unique_ptr<TreelandPictureControl> pictureControl;
    };

    static void handleGlobal(void *data, struct wl_registry *registry, uint32_t name,
                             const char *interface, uint32_t version);
    static void handleGlobalRemove(void *data, struct wl_registry *registry, uint32_t name);

    struct wl_display *m_display = nullptr;
    struct wl_registry *m_registry = nullptr;
    std::unique_ptr<TreelandOutputManager> m_manager;
    std::unique_ptr<TreelandOutputUuidManager> m_uuidManager;
    std::vector<Output> m_outputs;
};

} // namespace TreelandBrightnessPrivate

class TreelandBrightnessController
{
public:
    bool changeBrightness(bool raised);
};

#endif // TREELANDBRIGHTNESSCONTROLLER_H
