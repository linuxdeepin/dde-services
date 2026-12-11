// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "shortcutlogging.h"

#include "translationmanager.h"
#include "shortcutmanager.h"

#include <QCoreApplication>
#include <QTranslator>
#include <QDebug>
#include <QLocale>
#include <QDir>
#include <QFile>

TranslationManager::TranslationManager(QObject *parent)
    : QObject(parent)
{

}

TranslationManager::~TranslationManager()
{
    qDeleteAll(m_translators);
}

void TranslationManager::init()
{
    reload();
}

void TranslationManager::reload()
{
    // Delete old translators
    qDeleteAll(m_translators);
    m_translators.clear();

    const QString currentLanguage = QLocale::system().name();

    for (const QString &directory : translationDirectories()) {
        const QDir dir(directory);
        const QStringList appIds = dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QString &appId : appIds) {
            if (m_translators.contains(appId))
                continue;

            const QString filePath = dir.filePath(QStringLiteral("%1/%1_%2.qm").arg(appId, currentLanguage));
            if (!QFile::exists(filePath))
                continue;

            auto *translator = new QTranslator(this);
            if (translator->load(filePath)) {
                qCInfo(logShortcut) << "Loaded translator for appId:" << appId << "from" << filePath;
                m_translators.insert(appId, translator);
            } else {
                qCWarning(logShortcut) << "Failed to load translator for appId:" << appId << "from" << filePath;
                delete translator;
            }
        }
    }
}

QString TranslationManager::translate(const QString &appId, const QString &key) const
{
    if (m_translators.contains(appId)) {
        // Use appId as context as per proposal
        QString result = m_translators[appId]->translate(appId.toUtf8().constData(), key.toUtf8().constData());
        if (!result.isEmpty()) {
            return result;
        }
    }

    qCDebug(logShortcut) << "Translation not found for key:" << key << "in appId:" << appId;
    return key; // Fallback to key
}

void TranslationManager::onLocaleChanged()
{
    reload();
}

QStringList TranslationManager::translationDirectories() const
{
    const QString envPath = qEnvironmentVariable("DDE_SHORTCUT_I18N_PATH");
    if (!envPath.isEmpty())
        return {envPath};

    QStringList directories = shortcutDataDirectories();
    for (QString &directory : directories)
        directory = QDir(directory).filePath(QStringLiteral("translations"));
    return directories;
}
