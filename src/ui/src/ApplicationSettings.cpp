/*
 * This file is part of WinJACKNexus.
 *
 * WinJACKNexus is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Affero General Public License as published
 * by the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * WinJACKNexus is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU Affero General Public License for more details.
 *
 * SPDX-License-Identifier: AGPL-3.0-only
 */
#include <WinJACKNexus/UI/ApplicationSettings.hpp>
#include <WinJACKNexus/Common/ProcessPriority.hpp>

#include <QSettings>
#include <QTimer>
#include <QDebug>
#include <Windows.h>
#include <algorithm>
#include <cmath>

namespace WinJACKNexus::UI {

namespace {

constexpr int defaultFrameRate = 60;

ApplicationSettings::RackFanMode normalizedFanMode(int mode) noexcept
{
    using Mode = ApplicationSettings::RackFanMode;
    return mode == int(Mode::stationary) || mode == int(Mode::constant) ? Mode(mode) : Mode::signal;
}

double normalizedFanWindow(double seconds) noexcept
{
    if (!std::isfinite(seconds))
        return 2.0;
    const auto range = std::clamp(seconds, ApplicationSettings::minFanWindowSeconds,
                                  ApplicationSettings::maxFanWindowSeconds);
    return std::round(range * 10.0) / 10.0;
}

int normalizedFrameRate(int framesPerSecond) noexcept
{
    switch (framesPerSecond) {
    case 30:
    case 60:
    case 120:
        return framesPerSecond;
    default:
        return defaultFrameRate;
    }
}

}

ApplicationSettings& ApplicationSettings::instance()
{
    static auto* settings = new ApplicationSettings;
    return *settings;
}

ApplicationSettings::ApplicationSettings()
{
    QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, QStringLiteral("WinJACKNexus"), QStringLiteral("Application"));
    bool ok = false;
    const auto appearance = settings.value(QStringLiteral("rackAppearance")).toString();
    rackAppearance_ =
        appearance == QStringLiteral("digital") ? RackAppearance::digital : RackAppearance::hardware;
    rackOpenInTabs_ = settings.value(QStringLiteral("rackOpenMode")).toString() != QStringLiteral("window");
    const auto mode = settings.value(QStringLiteral("rackFanMode"), int(RackFanMode::signal)).toInt(&ok);
    rackFanMode_ = ok ? normalizedFanMode(mode) : RackFanMode::signal;
    const int speed = settings.value(QStringLiteral("rackFanSpeedPercent"), 50).toInt(&ok);
    rackFanSpeedPercent_ = ok ? std::clamp(speed, 1, 100) : 50;
    const auto seconds = settings.value(QStringLiteral("rackFanWindowSeconds"), 2.0).toDouble(&ok);
    rackFanWindowSeconds_ = ok ? normalizedFanWindow(seconds) : 2.0;
    rackSoundsEnabled_ = settings.value(QStringLiteral("rackSoundsEnabled"), false).toBool();
    rackSoundDevice_ = settings.value(QStringLiteral("rackSoundDevice")).toString();
    frameRate_ = normalizedFrameRate(settings.value(QStringLiteral("frameRate"), defaultFrameRate).toInt());
    peakValueRefreshMilliseconds_ = std::clamp(
        settings.value(QStringLiteral("peakValueRefreshMilliseconds"), 50).toInt(), 8, 1000);
    const auto hold = settings.value(QStringLiteral("peakHoldSeconds"), 1.0).toDouble();
    peakHoldSeconds_ = std::isfinite(hold) ? std::clamp(hold, 0.0, 10.0) : 1.0;
    const auto requested = Common::configuredProcessPriorityClass();
    QString error;
    if (!Common::applyProcessPriorityClass(requested, &error))
        qWarning().noquote() << "Saved process priority:" << error;
    processPriorityClass_ = GetPriorityClass(GetCurrentProcess());
    // Do not launch children with a priority that the OS rejected at startup.
    settings.setValue(QStringLiteral("processPriorityClass"), processPriorityClass_);
}

ApplicationSettings::RackAppearance ApplicationSettings::rackAppearance() const noexcept
{
    return rackAppearance_;
}

void ApplicationSettings::setRackAppearance(RackAppearance appearance)
{
    const auto mode = appearance == RackAppearance::digital ? appearance : RackAppearance::hardware;
    if (mode == rackAppearance_)
        return;
    rackAppearance_ = mode;
    QSettings(QSettings::defaultFormat(), QSettings::UserScope, QStringLiteral("WinJACKNexus"),
              QStringLiteral("Application"))
        .setValue(QStringLiteral("rackAppearance"),
                  mode == RackAppearance::digital ? QStringLiteral("digital") : QStringLiteral("hardware"));
    Q_EMIT rackAppearanceChanged(mode);
}

bool ApplicationSettings::rackOpenInTabs() const noexcept
{
    return rackOpenInTabs_;
}

void ApplicationSettings::setRackOpenInTabs(bool enabled)
{
    if (rackOpenInTabs_ == enabled)
        return;
    rackOpenInTabs_ = enabled;
    QSettings(QSettings::defaultFormat(), QSettings::UserScope, QStringLiteral("WinJACKNexus"),
              QStringLiteral("Application"))
        .setValue(QStringLiteral("rackOpenMode"), enabled ? QStringLiteral("tab") : QStringLiteral("window"));
    Q_EMIT rackOpenInTabsChanged(enabled);
}

ApplicationSettings::RackFanMode ApplicationSettings::rackFanMode() const noexcept
{
    return rackFanMode_;
}

void ApplicationSettings::setRackFanMode(RackFanMode mode)
{
    mode = normalizedFanMode(int(mode));
    if (mode == rackFanMode_)
        return;
    rackFanMode_ = mode;
    QSettings(QSettings::defaultFormat(), QSettings::UserScope, QStringLiteral("WinJACKNexus"),
              QStringLiteral("Application"))
        .setValue(QStringLiteral("rackFanMode"), int(mode));
    Q_EMIT rackFanModeChanged(mode);
}

int ApplicationSettings::rackFanSpeedPercent() const noexcept
{
    return rackFanSpeedPercent_;
}

void ApplicationSettings::setRackFanSpeedPercent(int percent)
{
    percent = std::clamp(percent, 1, 100);
    if (percent == rackFanSpeedPercent_)
        return;
    rackFanSpeedPercent_ = percent;
    QSettings(QSettings::defaultFormat(), QSettings::UserScope, QStringLiteral("WinJACKNexus"),
              QStringLiteral("Application"))
        .setValue(QStringLiteral("rackFanSpeedPercent"), percent);
    Q_EMIT rackFanSpeedPercentChanged(percent);
}

double ApplicationSettings::rackFanWindowSeconds() const noexcept
{
    return rackFanWindowSeconds_;
}

void ApplicationSettings::setRackFanWindowSeconds(double seconds)
{
    const auto normalized = normalizedFanWindow(seconds);
    if (normalized == rackFanWindowSeconds_)
        return;
    rackFanWindowSeconds_ = normalized;
    QSettings(QSettings::defaultFormat(), QSettings::UserScope, QStringLiteral("WinJACKNexus"),
              QStringLiteral("Application"))
        .setValue(QStringLiteral("rackFanWindowSeconds"), normalized);
    Q_EMIT rackFanWindowSecondsChanged(normalized);
}

bool ApplicationSettings::rackSoundsEnabled() const noexcept
{
    return rackSoundsEnabled_;
}

void ApplicationSettings::setRackSoundsEnabled(bool enabled)
{
    if (enabled == rackSoundsEnabled_)
        return;
    rackSoundsEnabled_ = enabled;
    QSettings(QSettings::defaultFormat(), QSettings::UserScope, QStringLiteral("WinJACKNexus"),
              QStringLiteral("Application"))
        .setValue(QStringLiteral("rackSoundsEnabled"), enabled);
    Q_EMIT rackSoundsEnabledChanged(enabled);
}

QString ApplicationSettings::rackSoundDevice() const
{
    return rackSoundDevice_;
}

void ApplicationSettings::setRackSoundDevice(const QString &endpoint)
{
    if (rackSoundDevice_ == endpoint)
        return;
    rackSoundDevice_ = endpoint;
    QSettings(QSettings::defaultFormat(), QSettings::UserScope, QStringLiteral("WinJACKNexus"),
              QStringLiteral("Application"))
        .setValue(QStringLiteral("rackSoundDevice"), endpoint);
    Q_EMIT rackSoundDeviceChanged(endpoint);
}

int ApplicationSettings::frameRate() const noexcept
{
    return frameRate_;
}

void ApplicationSettings::setFrameRate(int framesPerSecond)
{
    const auto normalizedRate = normalizedFrameRate(framesPerSecond);
    QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, QStringLiteral("WinJACKNexus"), QStringLiteral("Application"));
    settings.setValue(QStringLiteral("frameRate"), normalizedRate);
    if (frameRate_ == normalizedRate)
        return;
    frameRate_ = normalizedRate;
    Q_EMIT frameRateChanged(frameRate_);
}

int ApplicationSettings::peakValueRefreshMilliseconds() const noexcept
{
    return peakValueRefreshMilliseconds_;
}

void ApplicationSettings::setPeakValueRefreshMilliseconds(int milliseconds)
{
    const auto normalized = std::clamp(milliseconds, 8, 1000);
    if (peakValueRefreshMilliseconds_ == normalized) return;
    peakValueRefreshMilliseconds_ = normalized;
    QSettings(QSettings::defaultFormat(), QSettings::UserScope, QStringLiteral("WinJACKNexus"), QStringLiteral("Application"))
        .setValue(QStringLiteral("peakValueRefreshMilliseconds"), normalized);
    Q_EMIT peakValueRefreshMillisecondsChanged(normalized);
}

double ApplicationSettings::peakHoldSeconds() const noexcept
{
    return peakHoldSeconds_;
}

void ApplicationSettings::setPeakHoldSeconds(double seconds)
{
    const auto normalized = std::isfinite(seconds) ? std::clamp(seconds, 0.0, 10.0) : 1.0;
    if (peakHoldSeconds_ == normalized) return;
    peakHoldSeconds_ = normalized;
    QSettings(QSettings::defaultFormat(), QSettings::UserScope, QStringLiteral("WinJACKNexus"), QStringLiteral("Application"))
        .setValue(QStringLiteral("peakHoldSeconds"), normalized);
    Q_EMIT peakHoldSecondsChanged(normalized);
}

quint32 ApplicationSettings::processPriorityClass() const noexcept
{
    return processPriorityClass_;
}

bool ApplicationSettings::setProcessPriorityClass(quint32 priorityClass, QString* error)
{
    if (!Common::applyProcessPriorityClass(priorityClass, error))
        return false;
    QSettings(QSettings::defaultFormat(), QSettings::UserScope,
        QStringLiteral("WinJACKNexus"), QStringLiteral("Application"))
        .setValue(QStringLiteral("processPriorityClass"), priorityClass);
    if (processPriorityClass_ != priorityClass) {
        processPriorityClass_ = priorityClass;
        Q_EMIT processPriorityClassChanged(priorityClass);
    }
    return true;
}

void bindRefreshTimer(QTimer& timer, QObject* owner)
{
    auto& settings = ApplicationSettings::instance();
    timer.setTimerType(Qt::PreciseTimer);
    timer.setInterval(1000 / settings.frameRate());
    QObject::connect(&settings, &ApplicationSettings::frameRateChanged, owner,
                     [&timer](int framesPerSecond) {
                         timer.setInterval(1000 / framesPerSecond);
                     });
}

}
