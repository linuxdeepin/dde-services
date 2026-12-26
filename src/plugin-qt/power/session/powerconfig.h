// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#pragma once

#include "powerconstants.h"

#include <DConfig>

namespace PowerDConfig {

inline int lidSwitchClosedAction(bool onBattery, bool docked,
                                 int batteryAction, int linePowerAction)
{
    return (!onBattery || docked) ? linePowerAction : batteryAction;
}

inline QVariant valueForHardware(Dtk::Core::DConfig *config, const QString &key, bool isDesktop)
{
    // Keep user values, including an explicitly saved old default, across upgrades.
    if (key == QLatin1String(kLinePowerSleepDelay) && isDesktop && config->isDefaultValue(key)) {
        return config->value(QLatin1String(kDesktopLinePowerSleepDelay), 0);
    }
    return config->value(key);
}

} // namespace PowerDConfig
