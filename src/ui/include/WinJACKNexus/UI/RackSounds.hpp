// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <WinJACKNexus/UI/Export.hpp>

#include <QList>
#include <QString>

namespace WinJACKNexus::UI
{
enum class RackSound
{
    powerOn,
    powerOff,
    connectCable,
    disconnectCable
};

struct RackSoundOutput
{
    QString id;
    QString name;
};

WINJACK_UI_API QList<RackSoundOutput> rackSoundOutputs();
// Called after a successful user edit on the GUI thread, never from the audio graph.
WINJACK_UI_API void playRackSound(RackSound sound);
}
