// SPDX-License-Identifier: AGPL-3.0-only
    auto rackFile = [this, canvas, rack, canvasTabs, openSubGraphWeak, removeSubGraph, subGraphPorts,
                     subGraphCanvases, restoredSubGraphs, collectSubGraphs, loadedModuleRecords,
                     refreshJackGraph](PatchbayCanvas *parent, const std::string &selected,
                                       const QPointF &position, bool save) {
        const auto generation = canvas->rackGeneration();
        const QPointer<PatchbayCanvas> guard(parent);
        const auto path = PatchbayDialogs::projectFile(parent, save, {}, true);
        if (path.isEmpty() || !guard || generation != canvas->rackGeneration())
            return;
        const auto base = parent->sceneContext().id + "/";
        if (save)
        {
            if (!Rack::saveArchive(path, base + selected, parent->subGraphName(selected),
                                   {collectSubGraphs(), loadedModuleRecords(), canvas->rackLayout()}))
                PatchbayDialogs::message(parent, QMessageBox::Warning, "rack.archive.save",
                                         "Save rack as .wjnrack...", "rack.archive.saveFailed",
                                         "Could not save the rack. Choose a writable .wjnrack file.");
            return;
        }

        const auto opener = openSubGraphWeak.lock();
        const auto id = parent->nextSubGraphId();
        const auto context = base + id;
        Rack::Archive archive;
        QString error;
        auto reportError = [&] {
            if (error.isEmpty())
                error = patchText("rack.archive.invalid",
                                  "Check the .wjnrack format, devices and internal connections.");
            PatchbayDialogs::message(parent, QMessageBox::Warning, "rack.archive.import",
                                     "Import .wjnrack...", "rack.archive.importFailed",
                                     "Rack import failed.\n{reason}", QMessageBox::Ok, QMessageBox::Ok,
                                     {{"reason", error}});
        };
        if (!opener || !Rack::readArchive(path, context, archive, error) ||
            !resolveRackModules(archive, error))
        {
            reportError();
            return;
        }
        // Keep the original node and all parent routes intact. The new sibling
        // is the only branch that may be removed if installation fails.
        const auto before = parent->subGraphNodes();
        auto nodes = before;
        nodes.push_back({id, archive.graphs.front().context.title, position});
        parent->restoreSubGraphNodes(std::move(nodes));
        bool ready = true;
        for (const auto &record : archive.graphs)
        {
            const auto &child = record.context.id;
            const auto slash = child.rfind('/');
            auto *owner = parent;
            if (child != context)
                owner = subGraphCanvases->at(child.substr(0, slash)).data();
            restoredSubGraphs->emplace(child, record);
            (*opener)(owner, child.substr(slash + 1));
            restoredSubGraphs->erase(child);
            if (!subGraphCanvases->contains(child) || !subGraphCanvases->at(child) ||
                !subGraphPorts->contains(child) || !subGraphPorts->at(child))
            {
                ready = false;
                break;
            }
            subGraphPorts->at(child)->ioPower->muted.store(archive.layout.muted(child, "@io"));
        }
        canvasTabs->setCurrentWidget(parent);
        const auto root = subGraphPorts->find(rootSubGraphContext(context));
        if (!ready || root == subGraphPorts->end() || !root->second ||
            !installRackDevices(archive, *root->second, rack, loadedModuleNodes_, error))
        {
            if ((*removeSubGraph)(parent, id, false))
                parent->restoreSubGraphNodes(before);
            else
                error = patchText("rack.archive.rollback",
                                  "Could not reactivate the original rack. Check the audio service.");
            reportError();
            return;
        }
        for (const auto &record : archive.graphs)
            subGraphCanvases->at(record.context.id)->restoreLogicalConnections(record.connections);
        Rack::restorePositions(archive);
        for (auto &[key, layout] : archive.layout.cabinets)
            canvas->rackLayout().cabinets.insert_or_assign(key, std::move(layout));
        parent->markProjectDirty();
        canvas->markProjectDirty();
        canvas->invalidateRack();
        refreshJackGraph();
        parent->selectNode(id);
        if (!selected.empty())
            for (auto *item : parent->scene()->selectedItems())
                parent->ensureVisible(item);
    };
