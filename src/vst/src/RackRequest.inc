// SPDX-License-Identifier: AGPL-3.0-only
    // Optional v1 rack commands. The pipe is instance-specific, and every mutating
    // request must also match the generation the caller originally enumerated.
    const char *rackRequest(const char *json)
    {
        rackReply_ = "{}";
        if (!json || !process_ || process_->state() != QProcess::Running || bypassed_)
            return rackReply_.constData();
        const auto data = QJsonDocument::fromJson(json).object();
        const auto op = data.value("op").toString();
        if (op != "caps" && (data.value("generation").toString() != pipeName_ || !rackCapable_))
            return rackReply_.constData();
        // A VST node owns exactly one worker. Sample that worker on the
        // control thread without involving the audio callback or its pipe.
        if (op == "resources")
        {
            const auto pid = process_->processId();
            const auto handle =
                pid > 0 ? OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, DWORD(pid)) : nullptr;
            if (!handle)
                return rackReply_.constData();
            FILETIME created{}, exited{}, kernel{}, user{};
            PROCESS_MEMORY_COUNTERS memory{};
            const bool sampled = GetProcessTimes(handle, &created, &exited, &kernel, &user) &&
                                 K32GetProcessMemoryInfo(handle, &memory, sizeof(memory));
            CloseHandle(handle);
            if (!sampled)
                return rackReply_.constData();
            const auto ticks = [](FILETIME time) {
                return (quint64(time.dwHighDateTime) << 32) | time.dwLowDateTime;
            };
            const QJsonObject response{{"ok", true},
                                       {"generation", pipeName_},
                                       {"cpuMs", (ticks(kernel) + ticks(user)) / 10000.0},
                                       {"elapsedMs", double(GetTickCount64())},
                                       {"workingSetMiB", memory.WorkingSetSize / 1048576.0}};
            rackReply_ = QJsonDocument(response).toJson(QJsonDocument::Compact);
            return rackReply_.constData();
        }
        QByteArray command = "rack1 ";
        if (op == "caps")
            command += "caps";
        else if (op == "list")
            command += "list " + QByteArray::number(data.value("first").toInt()) + " 16";
        else if (op == "read")
        {
            const auto ids = data.value("ids").toArray();
            if (ids.isEmpty() || ids.size() > 24)
                return rackReply_.constData();
            command += "read";
            for (const auto &value : ids)
            {
                bool valid{};
                const auto id = value.toString().toUInt(&valid);
                if (!valid)
                    return rackReply_.constData();
                command += " " + QByteArray::number(id);
            }
        }
        else if (op == "set" || op == "begin" || op == "end")
        {
            bool valid{};
            const auto id = data.value("id").toString().toUInt(&valid);
            if (!valid)
                return rackReply_.constData();
            command += op.toUtf8() + " " + QByteArray::number(id);
            if (op == "set")
            {
                const auto value = data.value("value").toDouble(-1);
                if (value < 0 || value > 1 || !std::isfinite(value))
                    return rackReply_.constData();
                command +=
                    " " + QByteArray::number(value, 'g', 17) + " " + QByteArray::number(++rackSequence_);
            }
        }
        else
            return rackReply_.constData();
        auto reply =
            QJsonDocument::fromJson(sendPipeCommand(command + '\n', op == "caps" ? 500 : 100).toUtf8())
                .object();
        if (reply.value("protocol").toInt() != 1 || !reply.value("ok").toBool())
            return rackReply_.constData();
        if (op == "caps")
        {
            rackCapable_ = true;
            const auto name =
                internalPluginName_.isEmpty() ? QFileInfo(path_).completeBaseName() : internalPluginName_;
            reply.insert("name", clientName_.isEmpty() ? name : clientName_);
            reply.insert("format", path_.endsWith(".vst3", Qt::CaseInsensitive) ? "VST3" : "VST2");
        }
        reply.insert("generation", pipeName_);
        rackReply_ = QJsonDocument(reply).toJson(QJsonDocument::Compact);
        return rackReply_.constData();
    }
