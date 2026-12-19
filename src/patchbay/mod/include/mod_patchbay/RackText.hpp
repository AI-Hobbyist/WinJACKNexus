// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <WinJACKNexus/UI/LocalizedText.hpp>

namespace WinJACKNexus::Patchbay::Rack
{
inline QString rackText(const char *key, const char *english, const QVariantMap &arguments = {})
{
    return UI::localizedText("patchbay", key, english, arguments);
}

// Translate only the generated label. The original name and JACK identity
// remain independent of the display language and of user-defined names.
inline QString interfaceLabel(const QString &type, const QString &name, QString *shortLabel = nullptr)
{
    const auto prefix = type == "audio_in"    ? "Sub Graph Audio In"
                        : type == "audio_out" ? "Sub Graph Audio Out"
                        : type == "midi_in"   ? "Sub Graph MIDI In"
                                              : "Sub Graph MIDI Out";
    const auto number = name.section(' ', -1);
    const bool automatic = number.toUInt() > 0 && name == QString::fromLatin1(prefix) + " " + number;
    if (shortLabel)
        *shortLabel = automatic ? (type.startsWith("midi_") ? "M" + number : number) : name;
    if (automatic)
        return rackText(("interface." + type).toUtf8().constData(), prefix) + " " + number;
    return name;
}
}
