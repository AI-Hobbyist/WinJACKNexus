// SPDX-License-Identifier: AGPL-3.0-only
    // Included in Vst3Plugin. Only the editor dispatcher touches IEditController.
    std::string rackRequest(std::string_view command) override
    {
        std::string response, error;
        if (!editor_.run(
                [&] {
                    if (!component_ || !initializeControllerOnUiThread(error))
                        return false;
                    if (!rackInspected_)
                    {
                        if (auto *view = controller_->createView(Steinberg::Vst::ViewType::kEditor))
                        {
                            rackEditor = true;
                            view->release();
                        }
                        rackInspected_ = true;
                    }
                    collectFeedback();
                    response = dispatchRack(command);
                    return true;
                },
                error))
            return rackError;
        return response;
    }

  private:
    static std::string parameterText(const Steinberg::Vst::TChar *text)
    {
        const auto *wide = reinterpret_cast<const wchar_t *>(text);
        return utf8FromWide(std::wstring(wide, wcsnlen_s(wide, 128)));
    }

    void collectFeedback()
    {
        auto apply = [this](std::uint32_t id, float value) {
            if (std::abs(controller_->getParamNormalized(id) - value) > 0.0000001)
            {
                applying_.store(true, std::memory_order_relaxed);
                controller_->setParamNormalized(id, value);
                applying_.store(false, std::memory_order_relaxed);
            }
        };
        toController_.drain(apply);
        if (toController_.overflow.exchange(false))
            ++rackRevision;
        if (toProcessor_.overflow.exchange(false))
        {
            // A burst of more distinct controller IDs than one block accepts is
            // reconciled from the actual controller on subsequent control calls.
            rescan_ = 0;
        }
        Steinberg::Vst::ParameterInfo parameter{};
        while (rescan_ >= 0 && rescan_ < rackCount())
        {
            if (controller_->getParameterInfo(rescan_, parameter) == Steinberg::kResultOk &&
                !(parameter.flags & Steinberg::Vst::ParameterInfo::kIsReadOnly) &&
                !toProcessor_.put(parameter.id, controller_->getParamNormalized(parameter.id)))
            {
                toProcessor_.overflow.store(false);
                return;
            }
            ++rescan_;
        }
        rescan_ = -1;
    }

    int rackCount() const override
    {
        return controller_ ? controller_->getParameterCount() : 0;
    }

    void indexRackParameters()
    {
        if (indexRevision_ != rackRevision.load())
        {
            indexRevision_ = rackRevision.load();
            parameterIndices_.clear();
            bypassIndex_ = -1;
            Steinberg::Vst::ParameterInfo parameter{};
            const auto count = rackCount();
            for (int index = 0; index < count; ++index)
                if (controller_->getParameterInfo(index, parameter) == Steinberg::kResultOk)
                {
                    using Info = Steinberg::Vst::ParameterInfo;
                    parameterIndices_.emplace(parameter.id, index);
                    if (bypassIndex_ < 0 && (parameter.flags & Info::kIsBypass) &&
                        !(parameter.flags & (Info::kIsReadOnly | Info::kIsHidden)))
                        bypassIndex_ = index;
                }
        }
    }

    int rackBypassIndex() override
    {
        indexRackParameters();
        return bypassIndex_;
    }

    int rackIndex(std::uint32_t id) override
    {
        indexRackParameters();
        const auto found = parameterIndices_.find(id);
        return found == parameterIndices_.end() ? -1 : found->second;
    }

    bool rackRead(int index, RackParameter &entry, bool metadata) override
    {
        using namespace Steinberg::Vst;
        ParameterInfo parameter{};
        if (!controller_ || controller_->getParameterInfo(index, parameter) != Steinberg::kResultOk)
            return false;
        entry.id = parameter.id;
        entry.value = controller_->getParamNormalized(entry.id);
        if (!std::isfinite(entry.value))
            return false;
        String128 text{};
        if (controller_->getParamStringByValue(entry.id, entry.value, text) == Steinberg::kResultOk)
            entry.text = parameterText(text);
        if (!metadata)
            return true;
        entry.name = parameterText(parameter.title);
        entry.unit = parameterText(parameter.units);
        entry.steps = std::max(0, int(parameter.stepCount));
        entry.writable = !(parameter.flags & (ParameterInfo::kIsReadOnly | ParameterInfo::kIsHidden));
        entry.bypass = parameter.flags & ParameterInfo::kIsBypass;
        entry.list = (parameter.flags & ParameterInfo::kIsList) && entry.steps > 0;
        entry.range = std::make_pair(controller_->normalizedParamToPlain(entry.id, 0),
                                     controller_->normalizedParamToPlain(entry.id, 1));
        Steinberg::FUnknownPtr<IUnitInfo> units(controller_);
        if (units)
        {
            UnitInfo unit{};
            for (int group = 0; group < units->getUnitCount(); ++group)
                if (units->getUnitInfo(group, unit) == Steinberg::kResultOk && unit.id == parameter.unitId)
                {
                    entry.group = parameterText(unit.name);
                    break;
                }
        }
        if (entry.list && entry.steps <= 128)
        {
            size_t bytes = 0;
            for (int step = 0; step <= entry.steps; ++step)
            {
                if (controller_->getParamStringByValue(entry.id, double(step) / entry.steps, text) !=
                    Steinberg::kResultOk)
                    break;
                auto label = parameterText(text);
                if ((bytes += label.size()) > 3800)
                    break;
                entry.choices.push_back(std::move(label));
            }
            if (int(entry.choices.size()) != entry.steps + 1)
                entry.choices.clear();
        }
        return true;
    }

    bool rackWrite(std::uint32_t id, double value) override
    {
        applying_.store(true, std::memory_order_relaxed);
        const auto result = controller_->setParamNormalized(id, value);
        applying_.store(false, std::memory_order_relaxed);
        if (result != Steinberg::kResultOk)
            return false;
        toProcessor_.put(id, controller_->getParamNormalized(id));
        return true;
    }

    void enqueueEdits() noexcept
    {
        outputParameterChanges_.clearQueue();
        toProcessor_.drain([this](std::uint32_t id, float value) {
            Steinberg::int32 queueIndex{}, pointIndex{};
            if (auto *queue = inputParameterChanges_.addParameterData(id, queueIndex))
                queue->addPoint(0, value, pointIndex);
            else
                toProcessor_.overflow.store(true, std::memory_order_release);
        });
    }

    void collectOutput() noexcept
    {
        for (Steinberg::int32 i = 0; i < outputParameterChanges_.getParameterCount(); ++i)
        {
            auto *queue = outputParameterChanges_.getParameterData(i);
            if (!queue || queue->getPointCount() == 0)
                continue;
            Steinberg::int32 offset{};
            double value{};
            if (queue->getPoint(queue->getPointCount() - 1, offset, value) == Steinberg::kResultOk)
                toController_.put(queue->getParameterId(), value);
        }
    }

    std::map<std::uint32_t, int> parameterIndices_;
    std::uint32_t indexRevision_{};
    int bypassIndex_{-1};
    ParameterMailbox toProcessor_, toController_;
    std::atomic<bool> applying_{false};
    bool rackInspected_{};
    int rescan_ = -1;
    FixedParameterChanges<ParameterMailbox::capacity> outputParameterChanges_;

  public:
