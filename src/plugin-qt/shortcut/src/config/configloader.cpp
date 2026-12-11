// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "shortcutlogging.h"

#include "configloader.h"
#include "core/commandlineparser.h"
#include "core/shortcutmanager.h"

#include <algorithm>

#include <QDir>
#include <QDebug>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryFile>
#include <QSettings>
#include <QSet>
#include <QStandardPaths>
#include <QRegularExpression>

#include <DConfig>

const QString APP_ID = "org.deepin.dde.keybinding";
const QString CONFIG_NAME_SHORTCUT = "org.deepin.shortcut";
const QString CONFIG_NAME_GESTURE = "org.deepin.gesture";

DCORE_USE_NAMESPACE

static DConfig *createDConfig(const QString &name, const QString &subPath, QObject *parent)
{
    const QString normalized = CustomShortcutStore::normalizeSubPath(subPath);
    return DConfig::create(APP_ID, name, QStringLiteral("/") + normalized, parent);
}

static bool configValuesEqual(const QVariant &actual, const QVariant &expected)
{
    if (expected.metaType().id() == QMetaType::QStringList)
        return actual.toStringList() == expected.toStringList();

    return actual == expected;
}

static QStringList normalizeLegacyCustomCommand(const QStringList &storedCommand)
{
    if (storedCommand.size() != 1
            || !storedCommand.constFirst().contains(QRegularExpression(QStringLiteral("\\s")))) {
        return storedCommand;
    }

    const QString combinedCommand = storedCommand.constFirst();
    const QFileInfo programInfo(combinedCommand);
    if ((programInfo.isAbsolute() && programInfo.isFile() && programInfo.isExecutable())
            || !QStandardPaths::findExecutable(combinedCommand).isEmpty()) {
        return storedCommand;
    }

    const auto parsedCommand = CommandLineParser::split(combinedCommand);
    return parsedCommand.value_or(storedCommand);
}

ConfigLoader::ConfigLoader(QObject *parent)
    : QObject(parent)
{
}

void ConfigLoader::scanForConfigs()
{
    QSet<QString> foundSubPaths = discoverSubPaths();
    qCInfo(logShortcut) << "ConfigLoader: Found subpaths:" << foundSubPaths;

    for (const QString &subPath : foundSubPaths) {
        if (!m_loadedSubPaths.contains(subPath)) {
            loadConfig(subPath);
        }
    }
}

void ConfigLoader::reload()
{
    qCInfo(logShortcut) << "ConfigLoader reloading (Smart Diff INI-only)...";
    QSet<QString> currentSubPaths = discoverSubPaths();

    // Compare with existing configs (Remove Stale)
    QList<QString> existingSubPaths(m_loadedSubPaths.constBegin(), m_loadedSubPaths.constEnd());
    for (const QString &subPath : existingSubPaths) {
        if (!currentSubPaths.contains(subPath)) {
            qCInfo(logShortcut) << "Config removed:" << subPath;
            m_loadedSubPaths.remove(subPath);

            m_keys.erase(std::remove_if(m_keys.begin(), m_keys.end(),
                                        [&](const KeyConfig &c) { return c.subPath == subPath; }),
                         m_keys.end());
            m_gestures.erase(std::remove_if(m_gestures.begin(), m_gestures.end(),
                                            [&](const GestureConfig &c) { return c.subPath == subPath; }),
                             m_gestures.end());

            if (m_configs.contains(subPath)) {
                DConfig *config = m_configs.take(subPath);
                if (config) config->deleteLater();
            }

            emit configRemoved(subPath);
        }
    }

    // Add New
    for (const QString &subPath : currentSubPaths) {
        if (!m_loadedSubPaths.contains(subPath)) {
            qCInfo(logShortcut) << "Config added:" << subPath;
            loadConfig(subPath, true);
        }
    }

    // Content changes to existing entries are delivered via DConfig::valueChanged.
}

QStringList ConfigLoader::resettableHotkeyIds() const
{
    QStringList ids;

    for (const KeyConfig &key : m_keys) {
        // Runtime custom shortcuts are created from an empty DConfig template.
        // Resetting their hotkeys would therefore clear the user-defined binding
        // instead of restoring a meaningful default. KeybindingManager clears
        // only custom hotkeys that conflict with a restored built-in default.
        if (!key.modifiable || key.category == QLatin1String(CategoryKey::Custom))
            continue;
        DConfig *config = m_configs.value(key.subPath);
        if (config && config->isValid()
                && !config->isReadOnly(QStringLiteral("hotkeys"))
                && !config->isDefaultValue(QStringLiteral("hotkeys"))) {
            ids.append(key.getId());
        }
    }

    return ids;
}

QList<KeyConfig> ConfigLoader::resetHotkeys(const QStringList &ids)
{
    QList<KeyConfig> resetConfigs;

    // reset() is synchronous. Read the restored value immediately so Reset
    // can resolve conflicts in the same call instead of waiting for the later
    // DConfig valueChanged signal.
    for (const QString &id : ids) {
        DConfig *config = m_configs.value(id);
        if (config && config->isValid() && !config->isReadOnly(QStringLiteral("hotkeys"))) {
            config->reset("hotkeys");
            if (!config->isDefaultValue(QStringLiteral("hotkeys")))
                qCWarning(logShortcut) << "ConfigLoader: hotkeys did not reset to default:" << id;

            KeyConfig resetConfig;
            if (reloadKeyConfig(id, &resetConfig))
                resetConfigs.append(resetConfig);
        } else {
            qCWarning(logShortcut) << "ConfigLoader: hotkeys can not be reset:" << id;
        }
    }

    return resetConfigs;
}

bool ConfigLoader::reloadKeyConfig(const QString &id, KeyConfig *result)
{
    const QString normalizedId = CustomShortcutStore::normalizeSubPath(id);
    DConfig *config = m_configs.value(normalizedId);
    if (!config || !config->isValid()) {
        qCWarning(logShortcut) << "ConfigLoader: key config can not be reloaded:" << id;
        return false;
    }

    const KeyConfig reloadedConfig = parseKeyConfig(config);
    auto existing = std::find_if(m_keys.begin(), m_keys.end(),
                                 [&](const KeyConfig &item) { return item.subPath == normalizedId; });
    if (existing != m_keys.end())
        *existing = reloadedConfig;
    else
        m_keys.append(reloadedConfig);

    if (result)
        *result = reloadedConfig;
    return true;
}

bool ConfigLoader::updateValue(const QString &id, const QString &key, const QVariant &value)
{
    DConfig *config = m_configs.value(id);
    if (!config || !config->isValid() || config->isReadOnly(key)) {
        qCWarning(logShortcut) << "ConfigLoader: config not found or can not be changed:" << id << key << value;
        return false;
    }

    config->setValue(key, value);
    const QVariant actualValue = config->value(key);
    if (!configValuesEqual(actualValue, value)) {
        qCWarning(logShortcut) << "ConfigLoader: value verification failed:" << id << key
                   << "expected:" << value << "actual:" << actualValue;
        return false;
    }
    return true;
}

bool ConfigLoader::canUpdateValue(const QString &id) const
{
    DConfig *config = m_configs.value(id);
    return config && config->isValid() && !config->isReadOnly(QStringLiteral("hotkeys"));
}

QSet<QString> ConfigLoader::discoverSubPaths()
{
    QSet<QString> foundSubPaths;
    QSet<QString> seenIniFiles;
    for (const QString &directory : shortcutDataDirectories())
        foundSubPaths.unite(scanIniSubPaths(directory, seenIniFiles));
    m_customShortcutSubPaths = m_customStore.orderedSubPaths();
    for (const QString &subPath : std::as_const(m_customShortcutSubPaths))
        foundSubPaths.insert(subPath);

    return foundSubPaths;
}

QSet<QString> ConfigLoader::scanIniSubPaths(const QString &dirPath, QSet<QString> &seenIniFiles)
{
    QSet<QString> foundSubPaths;

    QDir regDir(dirPath);
    if (!regDir.exists()) {
        return foundSubPaths;
    }
    
    // Scan INIs
    // QSettings does not support backslash line continuation, so we read
    // the raw file, join continuation lines, then feed to QSettings.
    static const QRegularExpression reContinuation(QStringLiteral("\\\\\\s*\\n"));
    QStringList iniFiles = regDir.entryList(QStringList() << "*.ini", QDir::Files | QDir::NoDotAndDotDot);
    for (const QString &iniFile : iniFiles) {
        if (seenIniFiles.contains(iniFile))
            continue;

        QString fullPath = regDir.absoluteFilePath(iniFile);
        QFile file(fullPath);
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            qCWarning(logShortcut) << "ConfigLoader: Failed to open" << fullPath;
            continue;
        }
        QString content = QString::fromUtf8(file.readAll());
        content.replace(reContinuation, QString());

        // Write processed content to a temp file for QSettings
        // (QSettings does not support backslash line continuation natively).
        QTemporaryFile tmpFile;
        tmpFile.setAutoRemove(true);
        if (!tmpFile.open()) {
            qCWarning(logShortcut) << "ConfigLoader: Failed to create temp file for" << fullPath;
            continue;
        }
        tmpFile.write(content.toUtf8());
        tmpFile.flush();
        tmpFile.close();

        QSettings settings(tmpFile.fileName(), QSettings::IniFormat);
        settings.beginGroup("Config");

        QVariant subPathsVar = settings.value("SubPaths");
        if (!subPathsVar.isValid()) {
            subPathsVar = settings.value("SubPath");
        }

        QStringList subPaths;
        if (subPathsVar.typeId() == QMetaType::QStringList) {
            subPaths = subPathsVar.toStringList();
        } else {
            subPaths = subPathsVar.toString().split(",", Qt::SkipEmptyParts);
        }

        settings.endGroup();
        seenIniFiles.insert(iniFile);

        qCDebug(logShortcut) << "ConfigLoader: File:" << fullPath << "Parsed" << subPaths.size() << "subpaths";

        if (!subPaths.isEmpty()) {
            for (const QString &subPath : subPaths) {
                foundSubPaths.insert(subPath.trimmed());
            }
        }
    }

    return foundSubPaths;
}

bool ConfigLoader::saveCustomShortcut(const KeyConfig &config)
{
    const QString subPath = CustomShortcutStore::normalizeSubPath(config.subPath);
    DConfig *customDconfig = m_configs.value(subPath);
    const bool existingDConfig = customDconfig;
    if (!customDconfig) {
        customDconfig = m_customStore.createConfig(subPath, this);
        if (!customDconfig)
            return false;
        if (!customDconfig->isValid()) {
            qCWarning(logShortcut) << "ConfigLoader: failed to create custom shortcut DConfig:" << subPath;
            delete customDconfig;
            return false;
        }
    }

    KeyConfig storedConfig = config;
    storedConfig.subPath = subPath;
    if (!m_customStore.save(storedConfig, customDconfig)) {
        if (!existingDConfig) {
            m_customStore.reset(customDconfig, subPath);
            customDconfig->deleteLater();
        }
        return false;
    }
    if (!m_customShortcutSubPaths.contains(subPath))
        m_customShortcutSubPaths.append(subPath);

    auto existing = std::find_if(m_keys.begin(), m_keys.end(),
                                 [&](const KeyConfig &item) { return item.subPath == subPath; });
    if (existing != m_keys.end())
        *existing = storedConfig;
    else
        m_keys.append(storedConfig);

    m_loadedSubPaths.insert(subPath);
    if (!m_configs.contains(subPath)) {
        connect(customDconfig, &DConfig::valueChanged, this, [this, subPath, customDconfig](const QString &key) {
            if (!customDconfig->isValid() || !m_configs.contains(subPath)) {
                qCWarning(logShortcut) << "DConfig invalid or not found:" << subPath;
                return;
            }

            KeyConfig updatedConfig = parseKeyConfig(customDconfig);
            qCDebug(logShortcut) << "DConfig value changed:" << subPath << key;
            auto existing = std::find_if(m_keys.begin(), m_keys.end(),
                                         [&](const KeyConfig &item) { return item.subPath == subPath; });
            if (existing != m_keys.end()) {
                *existing = updatedConfig;
            } else {
                m_keys.append(updatedConfig);
            }
            emit keyConfigChanged(updatedConfig);
        });
        m_configs.insert(subPath, customDconfig);
    }

    return true;
}

bool ConfigLoader::updateCustomShortcut(const KeyConfig &config)
{
    const QString subPath = CustomShortcutStore::normalizeSubPath(config.subPath);
    DConfig *customDconfig = m_configs.value(subPath);
    if (!customDconfig) {
        qCWarning(logShortcut) << "ConfigLoader: custom shortcut config not found for update:" << subPath;
        return false;
    }

    KeyConfig storedConfig = config;
    storedConfig.subPath = subPath;
    if (!m_customStore.updateCustomShortcutFields(storedConfig, customDconfig))
        return false;

    auto existing = std::find_if(m_keys.begin(), m_keys.end(),
                                 [&](const KeyConfig &item) { return item.subPath == subPath; });
    if (existing != m_keys.end())
        *existing = storedConfig;
    else
        m_keys.append(storedConfig);

    m_loadedSubPaths.insert(subPath);
    return true;
}

bool ConfigLoader::removeCustomShortcut(const QString &subPath)
{
    const QString normalized = CustomShortcutStore::normalizeSubPath(subPath);
    if (normalized.isEmpty()) {
        return false;
    }

    DConfig *config = m_configs.value(normalized);
    if (!config || !config->isValid()) {
        qCWarning(logShortcut) << "ConfigLoader: custom shortcut config not found for removal:" << subPath;
        return false;
    }

    if (!m_customStore.removeSubPath(normalized)) {
        qCWarning(logShortcut) << "ConfigLoader: failed to remove custom shortcut subPath:" << normalized;
        return false;
    }
    m_customShortcutSubPaths.removeAll(normalized);

    m_configs.remove(normalized);
    disconnect(config, nullptr, this, nullptr);
    m_customStore.reset(config, normalized);

    m_loadedSubPaths.remove(normalized);
    m_keys.erase(std::remove_if(m_keys.begin(), m_keys.end(),
                                [&](const KeyConfig &config) { return config.subPath == normalized; }),
                 m_keys.end());

    if (config)
        config->deleteLater();

    return true;
}

void ConfigLoader::loadConfig(const QString &subPath, bool newOne)
{
    qCDebug(logShortcut) << "Loading config from:" << subPath;
    // Check if it's a shortcut or gesture config
    bool isKey = subPath.contains(".shortcut");
    bool isGesture = subPath.contains(".gesture");

    if (!isKey && !isGesture) {
        qCWarning(logShortcut) << "Skipping" << subPath << "(not shortcut or gesture)";
        return;
    }

    DConfig *config = createDConfig(isKey ? CONFIG_NAME_SHORTCUT : CONFIG_NAME_GESTURE,
                                    subPath, this);
    if (!config->isValid()) {
        qCWarning(logShortcut) << "Failed to create DConfig for" << subPath;
        delete config;
        return;
    }

    bool configCanNotChanged = false;
    if (isKey) {
        KeyConfig keyConfig = parseKeyConfig(config);
        if (!keyConfig.isValid()) {
            // isValid() requires enabled && non-empty appId/displayName.
            // Empty hotkeys are valid: ReplaceHotkey can intentionally leave
            // a shortcut unassigned so Reset can restore the default later.
            // Most commonly invalid configs are shipped-disabled hardware keys
            // (e.g. wlan with enabled=false). Remember the subPath so reload()
            // doesn't re-attempt and log this every dpkg trigger.
            qCWarning(logShortcut) << "Skipping invalid or disabled KeyConfig:" << subPath
                       << "(enabled=" << keyConfig.enabled
                       << ", appId set=" << !keyConfig.appId.isEmpty()
                       << ", displayName set=" << !keyConfig.displayName.isEmpty()
                       << ", hotkey count=" << keyConfig.hotkeys.size() << ")";
            m_loadedSubPaths.insert(subPath);
            config->deleteLater();
            return;
        }

        configCanNotChanged = !keyConfig.modifiable;
        qCDebug(logShortcut) << "Parsed KeyConfig:" << keyConfig.appId << keyConfig.hotkeys << subPath;
        m_loadedSubPaths.insert(subPath);
        m_keys.append(keyConfig);

        if (newOne) {
            emit keyConfigAdded(keyConfig);
        }
    } else {
        GestureConfig gestureConfig = parseGestureConfig(config);
        if (!gestureConfig.isValid()) {
            qCWarning(logShortcut) << "Skipping invalid or disabled GestureConfig:" << subPath
                       << "(enabled=" << gestureConfig.enabled
                       << ", appId set=" << !gestureConfig.appId.isEmpty()
                       << ", displayName set=" << !gestureConfig.displayName.isEmpty()
                       << ", gestureType=" << gestureConfig.gestureType
                       << ", fingerCount=" << gestureConfig.fingerCount << ")";
            m_loadedSubPaths.insert(subPath);
            config->deleteLater();
            return;
        }

        configCanNotChanged = !gestureConfig.modifiable;
        qCDebug(logShortcut) << "Parsed GestureConfig:" << gestureConfig.appId << subPath;
        m_loadedSubPaths.insert(subPath);
        m_gestures.append(gestureConfig);

        if (newOne) {
            emit gestureConfigAdded(gestureConfig);
        }
    }

    if (configCanNotChanged) {
        config->deleteLater();
    } else {
        connect(config, &DConfig::valueChanged, this, [this, subPath, isKey, config](const QString &key) {
            if (!config->isValid() || !m_configs.contains(subPath)) {
                qCWarning(logShortcut) << "DConfig invalid or not found:" << subPath;
                return;
            }

            qCDebug(logShortcut) << "DConfig value changed:" << subPath << key;
            if (isKey) {
                KeyConfig updatedConfig = parseKeyConfig(config);
                auto existing = std::find_if(m_keys.begin(), m_keys.end(),
                                             [&](const KeyConfig &item) { return item.subPath == subPath; });
                if (existing != m_keys.end()) {
                    *existing = updatedConfig;
                } else {
                    m_keys.append(updatedConfig);
                }
                emit keyConfigChanged(updatedConfig);
            } else {
                GestureConfig updatedConfig = parseGestureConfig(config);
                auto existing = std::find_if(m_gestures.begin(), m_gestures.end(),
                                             [&](const GestureConfig &item) { return item.subPath == subPath; });
                if (existing != m_gestures.end()) {
                    *existing = updatedConfig;
                } else {
                    m_gestures.append(updatedConfig);
                }
                emit gestureConfigChanged(updatedConfig);
            }
        });

        m_configs.insert(subPath, config);
    }
}

KeyConfig ConfigLoader::parseKeyConfig(DConfig *config)
{
    KeyConfig keyConfig;
    keyConfig.subPath = CustomShortcutStore::normalizeSubPath(config->subpath());
    keyConfig.appId = config->value("appId").toString();
    keyConfig.displayName = config->value("displayName").toString();
    keyConfig.displayOrder = config->value("displayOrder", -1).toInt();
    keyConfig.enabled = config->value("enabled").toBool();
    keyConfig.modifiable = config->value("modifiable").toBool();
    keyConfig.triggerType = config->value("triggerType").toInt();
    keyConfig.triggerValue = config->value("triggerValue").toStringList();
    keyConfig.category = config->value("category").toString();
    keyConfig.origin = keyConfig.category == QLatin1String(CategoryKey::Custom)
            ? ShortcutOrigin::Custom
            : ShortcutOrigin::Builtin;
    if (keyConfig.category == QLatin1String(CategoryKey::Custom)
            && keyConfig.triggerType == static_cast<int>(TriggerType::Command)) {
        keyConfig.triggerValue = normalizeLegacyCustomCommand(keyConfig.triggerValue);
    }
    keyConfig.hotkeys = config->value("hotkeys").toStringList();

    if (config->keyList().contains("keyEventFlags")) {
        // Parse keyEventFlags, default to Release (0x2) if not specified
        keyConfig.keyEventFlags = config->value("keyEventFlags", KeyEventFlag::Release).toInt();
    }
    
    return keyConfig;
}

GestureConfig ConfigLoader::parseGestureConfig(DConfig *config)
{
    GestureConfig gestureConfig;
    gestureConfig.subPath = CustomShortcutStore::normalizeSubPath(config->subpath());
    gestureConfig.appId = config->value("appId").toString();
    gestureConfig.displayName = config->value("displayName").toString();
    gestureConfig.displayOrder = config->value("displayOrder", -1).toInt();
    gestureConfig.enabled = config->value("enabled").toBool();
    gestureConfig.modifiable = config->value("modifiable").toBool();
    gestureConfig.triggerType = config->value("triggerType").toInt();
    gestureConfig.triggerValue = config->value("triggerValue").toStringList();
    gestureConfig.category = config->value("category").toString();
    gestureConfig.gestureType = config->value("gestureType").toInt();
    gestureConfig.fingerCount = config->value("fingerCount").toInt();
    gestureConfig.direction = config->value("direction").toInt();
    return gestureConfig;
}

void ConfigLoader::dumpConfigs()
{
    qCDebug(logShortcut) << "--- Registered Keybindings (from Config) --- keyEventFlags:1-press,2-release,4-autoRepeat---";
    for (const KeyConfig &config : m_keys) {
        qCDebug(logShortcut).noquote() << QString("  ID: %1").arg(config.getId());
        qCDebug(logShortcut).noquote() << QString("  Hotkeys: %1").arg(config.hotkeys.join(", "));
        qCDebug(logShortcut).noquote() << QString("  Action:  %1").arg(config.triggerValue.join(" "));
        qCDebug(logShortcut).noquote() << QString("  keyEventFlags: %1").arg(config.keyEventFlags);
        qCDebug(logShortcut) << "";
    }

    if (!m_gestures.isEmpty()) {
        qCDebug(logShortcut) << "--- Registered Gestures (from Config) ---";
        for (const GestureConfig &config : m_gestures) {
            QString directionStr;
            switch (config.direction) {
            case 1: directionStr = "Down"; break;
            case 2: directionStr = "Left"; break;
            case 3: directionStr = "Up"; break;
            case 4: directionStr = "Right"; break;
            default: directionStr = "None"; break;
            }

            qCDebug(logShortcut).noquote() << QString("  ID: %1").arg(config.getId());
            qCDebug(logShortcut).noquote() << QString("  Type:    %1 (%2 fingers, %3)")
                                 .arg(config.gestureType == 1 ? "Swipe" : "Hold")
                                 .arg(config.fingerCount)
                                 .arg(directionStr);
            qCDebug(logShortcut).noquote() << QString("  Action:  %1").arg(config.triggerValue.join(" "));
            qCDebug(logShortcut) << "";
        }
    }
}
