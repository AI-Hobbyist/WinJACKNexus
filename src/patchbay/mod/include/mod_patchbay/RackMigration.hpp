// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <mod_patchbay/PatchbayCanvas.hpp>

namespace WinJACKNexus::Patchbay::Rack
{
// All arguments except error are temporary decoder state. The caller publishes
// the snapshot and writes layout settings only after this function succeeds.
bool prepareProject(int version, Core::Snapshot &main, std::vector<PatchbayProjectModule> &modules,
                    std::vector<PatchbaySubGraphProject> &graphs, QJsonObject &report, QString &error);
bool requiresSplitters(const std::vector<PatchbayProjectModule> &modules);
}
