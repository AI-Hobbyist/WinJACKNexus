// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <mod_patchbay/PatchbayCanvas.hpp>

namespace WinJACKNexus::Patchbay::Rack
{
// The archive contains a single connected tree of canvases. No main graph,
// JACK session or host-wide settings can be restored from this format.
struct Archive
{
    std::vector<PatchbaySubGraphProject> graphs;
    std::vector<PatchbayProjectModule> modules;
    Layout layout;
    QJsonObject positions;
};

MOD_PATCHBAY_API bool saveArchive(const QString &path, const std::string &root, const QString &title,
                                  Archive archive);
MOD_PATCHBAY_API bool readArchive(const QString &path, const std::string &newRoot, Archive &archive,
                                  QString &error);
MOD_PATCHBAY_API void restorePositions(const Archive &archive);
}
