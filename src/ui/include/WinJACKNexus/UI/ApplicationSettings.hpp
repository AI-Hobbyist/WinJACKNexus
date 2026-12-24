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
#pragma once

#include <WinJACKNexus/UI/Export.hpp>

#include <QObject>

class QTimer;

namespace WinJACKNexus::UI {

class WINJACK_UI_API ApplicationSettings final : public QObject {
    Q_OBJECT

public:
    static ApplicationSettings& instance();

    enum class RackAppearance
    {
        hardware,
        digital
    };
    Q_ENUM(RackAppearance)
    enum class RackFanMode
    {
        stationary,
        constant,
        signal
    };
    Q_ENUM(RackFanMode)
    static constexpr double minFanWindowSeconds = 0.1;
    static constexpr double maxFanWindowSeconds = 30.0;
    RackAppearance rackAppearance() const noexcept;
    void setRackAppearance(RackAppearance appearance);
    bool rackOpenInTabs() const noexcept;
    void setRackOpenInTabs(bool enabled);
    RackFanMode rackFanMode() const noexcept;
    void setRackFanMode(RackFanMode mode);
    int rackFanSpeedPercent() const noexcept;
    void setRackFanSpeedPercent(int percent);
    double rackFanWindowSeconds() const noexcept;
    void setRackFanWindowSeconds(double seconds);
    bool rackSoundsEnabled() const noexcept;
    void setRackSoundsEnabled(bool enabled);
    QString rackSoundDevice() const;
    void setRackSoundDevice(const QString &endpoint);

    int frameRate() const noexcept;
    void setFrameRate(int framesPerSecond);
    int peakValueRefreshMilliseconds() const noexcept;
    void setPeakValueRefreshMilliseconds(int milliseconds);
    double peakHoldSeconds() const noexcept;
    void setPeakHoldSeconds(double seconds);
    quint32 processPriorityClass() const noexcept;
    bool setProcessPriorityClass(quint32 priorityClass, QString* error = nullptr);

Q_SIGNALS:
    void rackAppearanceChanged(RackAppearance appearance);
    void rackOpenInTabsChanged(bool enabled);
  void rackFanModeChanged(RackFanMode mode);
  void rackFanSpeedPercentChanged(int percent);
  void rackFanWindowSecondsChanged(double seconds);
  void rackSoundsEnabledChanged(bool enabled);
  void rackSoundDeviceChanged(const QString &endpoint);
    void frameRateChanged(int framesPerSecond);
    void peakValueRefreshMillisecondsChanged(int milliseconds);
    void peakHoldSecondsChanged(double seconds);
    void processPriorityClassChanged(quint32 priorityClass);

private:
    ApplicationSettings();

    RackFanMode rackFanMode_ = RackFanMode::signal;
    int rackFanSpeedPercent_ = 50;
    double rackFanWindowSeconds_ = 2.0;
    bool rackSoundsEnabled_ = false;
    QString rackSoundDevice_;
    int frameRate_ = 60;
    int peakValueRefreshMilliseconds_ = 50;
    double peakHoldSeconds_ = 1.0;
    quint32 processPriorityClass_ = 0x8000; // ABOVE_NORMAL_PRIORITY_CLASS
    RackAppearance rackAppearance_ = RackAppearance::hardware;
    bool rackOpenInTabs_ = true;
};

// Keep continuously refreshed views in step with the application FPS setting.
WINJACK_UI_API void bindRefreshTimer(QTimer& timer, QObject* owner);

}
