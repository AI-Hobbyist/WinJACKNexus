// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QSettings>

namespace WinJACKNexus::Common
{
// A blank preference follows the executable, including after a portable move.
// Only the existing CSV writer creates directories, when it has a record.
inline QString meterLogDirectory(const QString &configured = {})
{
    const auto path = configured.trimmed();
    if (path.isEmpty())
        return QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("lufs_log"));
    return QDir::fromNativeSeparators(QDir::cleanPath(QFileInfo(path).absoluteFilePath()));
}

inline void saveMeterLogDirectory(QSettings &settings, const QString &directory)
{
    const auto path = meterLogDirectory(directory);
    if (path.compare(meterLogDirectory(), Qt::CaseInsensitive) == 0)
        settings.remove(QStringLiteral("logRootDirectory"));
    else
        settings.setValue(QStringLiteral("logRootDirectory"), path);
}
} // namespace WinJACKNexus::Common
