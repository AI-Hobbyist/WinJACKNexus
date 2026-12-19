// SPDX-License-Identifier: AGPL-3.0-only
    std::string rackRequest(std::string_view command) override
    {
        if (!effect_)
            return rackError;
        std::string response, error;
        if (!editor_.run(
                [&] {
                    rackEditor = (effect_->flags & effFlagsHasEditor) != 0;
                    rackIdentity =
                        "vst2:" + std::to_string(effect_->uniqueID) + ":" + std::to_string(effect_->version);
                    vst2Edits.drain([this](std::uint32_t id, float normalized) {
                        if (id < static_cast<std::uint32_t>(parameterCount()))
                            reported_[id] = normalized;
                    });
                    if (vst2Edits.overflow.exchange(false))
                        ++rackRevision;
                    response = dispatchRack(command);
                    return true;
                },
                error))
            return rackError;
        return response;
    }

  private:
    int rackCount() const override
    {
        return effect_ && effect_->getParameter ? parameterCount() : 0;
    }

    std::string parameterLabel(int index, VstInt32 command) const
    {
        char buffer[256]{};
        effect_->dispatcher(effect_, command, index, 0, buffer, 0);
        return std::string(buffer, strnlen_s(buffer, sizeof(buffer)));
    }

    bool rackRead(int index, RackParameter &entry, bool metadata) override
    {
        float value{};
        if (!getParameter(index, value) || !std::isfinite(value))
            return false;
        entry.id = static_cast<std::uint32_t>(index);
        entry.value = value;
        if (auto reported = reported_.find(entry.id); reported != reported_.end())
        {
            // The callback is a notification, never a second parameter write.
            // Read back the actual value again on the next visible refresh.
            if (std::isfinite(reported->second))
                entry.value = reported->second;
            reported_.erase(reported);
        }
        entry.text = parameterLabel(index, effGetParamDisplay);
        if (!metadata)
            return true;
        entry.name = parameterLabel(index, effGetParamName);
        entry.unit = parameterLabel(index, effGetParamLabel);
        entry.writable = effect_->setParameter &&
                         effect_->dispatcher(effect_, effCanBeAutomated, index, 0, nullptr, 0) > 0;
        VstParameterProperties props{};
        if (effect_->dispatcher(effect_, effGetParameterProperties, index, 0, &props, 0))
        {
            if (props.flags & kVstParameterIsSwitch)
                entry.steps = 1;
            else if ((props.flags & kVstParameterUsesIntegerMinMax) && props.maxInteger > props.minInteger)
            {
                const int step =
                    props.flags & kVstParameterUsesIntStep ? std::max(1, int(props.stepInteger)) : 1;
                entry.steps =
                    int(std::min<double>(INT_MAX, (double(props.maxInteger) - props.minInteger) / step));
                entry.range = std::make_pair(double(props.minInteger), double(props.maxInteger));
            }
            else if ((props.flags & kVstParameterUsesFloatStep) && props.stepFloat > 0 &&
                     props.stepFloat <= 1)
                entry.steps = int(std::min<double>(INT_MAX, std::round(1.0 / props.stepFloat)));
            if (props.flags & kVstParameterSupportsDisplayCategory)
                entry.group.assign(props.categoryLabel,
                                   strnlen_s(props.categoryLabel, sizeof(props.categoryLabel)));
        }
        entry.signature =
            entry.name + "|" + entry.unit + "|" + entry.group + "|" + std::to_string(entry.steps);
        return true;
    }

    bool rackWrite(std::uint32_t id, double normalized) override
    {
        return setParameter(static_cast<int>(id), static_cast<float>(normalized));
    }

    std::map<std::uint32_t, float> reported_;

  public:
