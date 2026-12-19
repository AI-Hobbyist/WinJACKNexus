// SPDX-License-Identifier: AGPL-3.0-only
// Each DLL owns one effect family. Bind fields directly to the node's existing
// channel array so a rack gesture never restores a project or touches JACK.
class NativeRack
{
    struct Field
    {
        QString key, name, unit;
        double minimum{}, maximum{};
        QStringList labels;
        QList<int> codes;
        bool toggle{}, writable = true;
        std::function<double(int)> get;
        std::function<void(int, double)> set;

        bool bypass(int channel) const
        {
            return channel < 0 && key == "enabled";
        }
        double display(int channel) const
        {
            if (channel >= 0)
                return get(channel);
            // Gate and Delay use the first channel as their All display.
            // The remaining editors average continuous values, use AND
            // for toggles and show the first channel for enumerations.
            if (WJN_FX_MODULE_INDEX == 0 || WJN_FX_MODULE_INDEX == 5 || !labels.isEmpty())
                return get(0);
            double result = toggle ? 1.0 : 0.0;
            for (int i = 0; i < 8; ++i)
                result = toggle ? std::min(result, get(i)) : result + get(i) / 8;
            return result;
        }
        QJsonObject describe(int channel, bool details) const
        {
            const auto scope =
                channel < 0 ? QStringLiteral("all") : QString::fromLatin1(channelNames[channel]);
            const auto raw = display(channel);
            const auto index = codes.isEmpty() ? qRound(raw) : int(codes.indexOf(qRound(raw)));
            const double position = labels.isEmpty() ? (raw - minimum) / (maximum - minimum)
                                                     : double(index) / (labels.size() - 1);
            auto caption = QString::number(raw, 'g', 5);
            if (!labels.isEmpty())
                caption = labels.value(index);
            else if (toggle)
                caption = raw != 0 ? WinJACKNexus::UI::localizedText("patchbay", "rack.on", "On")
                                   : WinJACKNexus::UI::localizedText("patchbay", "rack.off", "Off");
            QJsonObject item{{"id", scope + "/" + key},
                             {"value", bypass(channel) ? 1 - position : position},
                             {"text", caption}};
            if (details)
            {
                const auto group =
                    channel < 0 ? WinJACKNexus::NativeFx::I18n::text("control.all", "All") : scope;
                item.insert("name", channel < 0 ? name : scope + " · " + name);
                item.insert("group", group);
                item.insert("unit", unit);
                item.insert("writable", writable);
                item.insert("steps", toggle ? 1 : std::max(0, int(labels.size()) - 1));
                item.insert("bypass", bypass(channel));
                item.insert("list", !labels.isEmpty());
                if (!labels.isEmpty())
                    item.insert("choices", QJsonArray::fromStringList(labels));
                else if (!toggle)
                {
                    item.insert("min", minimum);
                    item.insert("max", maximum);
                }
            }
            return item;
        }
        void write(int channel, double value) const
        {
            if (bypass(channel))
                value = 1 - value;
            double raw = minimum + value * (maximum - minimum);
            if (toggle)
                raw = value >= 0.5;
            if (!labels.isEmpty())
            {
                const int index = qRound(value * (labels.size() - 1));
                raw = codes.isEmpty() ? index : codes.at(index);
            }
            for (int i = channel < 0 ? 0 : channel; i < (channel < 0 ? 8 : channel + 1); ++i)
                set(i, raw);
        }
    };
    std::vector<Field> fields_;
    QString generation_ = QUuid::createUuid().toString(QUuid::WithoutBraces);
    QByteArray reply_;

    template <class Values> void bind(Values &values)
    {
        using P = typename Values::value_type;
        using WinJACKNexus::NativeFx::I18n::text;
        fields_.clear();
        auto add = [&](QString key, QString caption, auto member, double lo = 0, double hi = 1,
                       QString unit = {}, QStringList labels = {}, QList<int> codes = {}) -> Field & {
            auto field = [&values, member](int index) -> auto & {
                if constexpr (std::is_member_object_pointer_v<decltype(member)>)
                    return values[index].*member;
                else
                    return member(values[index]);
            };
            using T = std::remove_reference_t<decltype(field(0))>;
            Field item{key, caption, unit, lo, hi, labels, codes, std::is_same_v<T, bool>};
            item.get = [field](int index) {
                return double(field(index));
            };
            item.set = [field](int index, double raw) {
                field(index) = static_cast<T>(raw);
            };
            fields_.push_back(std::move(item));
            return fields_.back();
        };
        add("enabled", WinJACKNexus::UI::localizedText("patchbay", "rack.enabled", "Enabled"), &P::enabled);
#if WJN_FX_MODULE_INDEX == 0
        add("thresholdDb", text("control.threshold", "Threshold"), &P::thresholdDb, -60, 0, "dB");
        add("ratio", text("control.ratio", "Ratio"), &P::ratio, 1, 20, ":1");
        add("attackMs", text("control.attack", "Attack"), &P::attackMs, 0.1, 200, "ms");
        add("releaseMs", text("control.release", "Release"), &P::releaseMs, 1, 2000, "ms");
        add("floorDb", text("control.floor", "Floor"), &P::floorDb, -90, 0, "dB");
        add("holdDb", text("control.hysteresis", "Hysteresis"), &P::holdDb, 0, 24, "dB");
        add("sidechainFilter", text("control.sidechainFilter", "Sidechain filter"), &P::sidechainFilter);
        add("highPassHz", text("filter.highPass", "High-pass"), &P::highPassHz, 20, 2000, "Hz");
        add("lowPassHz", text("filter.lowPass", "Low-pass"), &P::lowPassHz, 500, 20000, "Hz");
#elif WJN_FX_MODULE_INDEX == 1
        add("outputGainDb", text("control.outputGain", "Output gain"), &P::outputGainDb, -24, 12, "dB");
        for (std::size_t i = 0; i < WinJACKNexus::Common::graphicEqBandCount; ++i)
        {
            const auto label = QString::number(WinJACKNexus::Common::graphicEqFrequencies[i], 'g', 5) + " Hz";
            add(
                "bands." + QString::number(i), label, [i](P &p) -> auto & { return p.bandGainsDb[i]; }, -12,
                12, "dB");
        }
#elif WJN_FX_MODULE_INDEX == 2
        add("centerFrequencyHz", text("control.centerFrequency", "Center frequency"), &P::centerFrequencyHz,
            1000, 12000, "Hz");
        add("bandwidthHz", text("control.bandwidth", "Bandwidth"), &P::bandwidthHz, 250, 12000, "Hz");
        add("thresholdDb", text("control.threshold", "Threshold"), &P::thresholdDb, -60, 0, "dB");
        add("attackMs", text("control.attack", "Attack"), &P::attackMs, 0, 100, "ms");
        add("releaseMs", text("control.release", "Release"), &P::releaseMs, 5, 1000, "ms");
        add("outputGainDb", text("control.outputGain", "Output gain"), &P::outputGainDb, -24, 12, "dB");
        add("mode", text("control.mode", "Mode:"), &P::mode, 0, 2, {},
            {text("mode.wideband", "Wideband"), text("mode.splitBand", "Split band"),
             text("mode.dynamicEq", "Dynamic EQ")});
        add("detector", text("control.detectorMode", "Detector:"), &P::detector, 0, 1, {},
            {QStringLiteral("RMS"), text("meter.peak", "Peak")});
        add("listen", text("control.monitor", "Monitor:"), &P::listen, 0, 2, {},
            {text("control.off", "Off"), text("listen.sibilance", "Sibilance"),
             text("listen.original", "Original")});
#elif WJN_FX_MODULE_INDEX == 3
        add("thresholdDb", text("control.threshold", "Threshold"), &P::thresholdDb, -60, 0, "dB");
        add("ratio", text("control.ratio", "Ratio"), &P::ratio, 1, 20, ":1");
        add("kneeDb", text("control.softKnee", "Soft knee"), &P::kneeDb, 0, 24, "dB");
        add("attackMs", text("control.attack", "Attack"), &P::attackMs, 0.1, 200, "ms");
        add("releaseMs", text("control.release", "Release"), &P::releaseMs, 1, 2000, "ms");
        add("makeupDb", text("control.makeupGain", "Makeup gain"), &P::makeupDb, -12, 24, "dB");
        add("rms", QStringLiteral("RMS"), &P::rms);
        add("autoMakeup", text("control.autoGain", "Auto gain"), &P::autoMakeup);
        add("sidechainFilter", text("control.sidechainFilter", "Sidechain filter"), &P::sidechainFilter);
        add("highPassHz", text("filter.highPass", "High-pass"), &P::highPassHz, 20, 2000, "Hz");
        add("lowPassHz", text("filter.lowPass", "Low-pass"), &P::lowPassHz, 500, 20000, "Hz");
#elif WJN_FX_MODULE_INDEX == 4
        add("thresholdDb", text("control.threshold", "Threshold"), &P::thresholdDb, -24, 6, "dB");
        add("ceilingDb", text("control.ceiling", "Output ceiling"), &P::ceilingDb, -12, 12, "dB");
        add("releaseMs", text("control.release", "Release"), &P::releaseMs, 10, 500, "ms");
        add("mode", text("control.mode", "Mode:"), &P::mode, 0, 2, {},
            {text("mode.transparent", "Transparent"), text("mode.modern", "Modern"),
             text("mode.brickwall", "Brickwall")});
        add("oversampling", text("control.oversampling", "Oversampling:"), &P::oversampling, 0, 2, {},
            {QStringLiteral("2×"), QStringLiteral("4×"), QStringLiteral("8×")}, {2, 4, 8});
        add("autoGain", text("control.autoGain", "Auto gain"), &P::autoGain);
        add("lookaheadDb", text("control.lookahead", "Unused"), &P::lookaheadDb, 0, 12, "dB").writable =
            false;
#elif WJN_FX_MODULE_INDEX == 5
        add("timeMs", text("control.delayTime", "Delay time"), &P::timeMs, 1, 2000, "ms");
        add("feedback", text("control.feedback", "Feedback"), &P::feedback, 0, 95, "%");
        add("wetDb", text("control.wet", "Wet"), &P::wetDb, -60, 6, "dB");
        add("dryDb", text("control.dry", "Dry"), &P::dryDb, -60, 6, "dB");
        add("highPassHz", text("filter.highPass", "High-pass"), &P::highPassHz, 20, 2000, "Hz");
        add("lowPassHz", text("filter.lowPass", "Low-pass"), &P::lowPassHz, 500, 20000, "Hz");
        add("sync", text("mode.sync", "Sync"), &P::sync);
        add("bpm", QStringLiteral("BPM"), &P::bpm, 30, 300, "BPM");
        add("note", text("control.noteValue", "Note value:"), &P::note, 0, 4, {},
            {QStringLiteral("1/16"), QStringLiteral("1/8"), QStringLiteral("1/4"), QStringLiteral("1/2"),
             QStringLiteral("1")});
        add("dotted", text("control.dottedNote", "Dotted"), &P::dotted);
        add("highPass",
            text("filter.highPass", "High-pass") + " · " +
                WinJACKNexus::UI::localizedText("patchbay", "rack.enabled", "Enabled"),
            &P::highPass);
        add("lowPass",
            text("filter.lowPass", "Low-pass") + " · " +
                WinJACKNexus::UI::localizedText("patchbay", "rack.enabled", "Enabled"),
            &P::lowPass);
        add("mixMode", text("control.mixMode", "Mix mode:"), &P::mixMode, 0, 1, {},
            {text("mode.normal", "Normal"), text("mode.additive", "Additive")});
#elif WJN_FX_MODULE_INDEX == 6
        for (int i = 0; i < 4; ++i)
        {
            const auto key = QStringLiteral("bands.%1.").arg(i);
            const auto prefix = QString::number(i + 1) + " · ";
            add(
                key + "frequencyHz", prefix + text("control.frequency", "Frequency"),
                [i](P &p) -> auto & { return p.bands[i].frequencyHz; }, 20, 20000, "Hz");
            add(
                key + "gainDb", prefix + text("control.gain", "Gain"),
                [i](P &p) -> auto & { return p.bands[i].gainDb; }, -18, 18, "dB");
            add(
                key + "q", prefix + text("control.qFactor", "Q factor"),
                [i](P &p) -> auto & { return p.bands[i].q; }, 0.1, 10);
            add(key + "enabled",
                prefix + WinJACKNexus::UI::localizedText("patchbay", "rack.enabled", "Enabled"),
                [i](P &p) -> auto & { return p.bands[i].enabled; });
            add(key + "shape",
                prefix + WinJACKNexus::UI::localizedText("patchbay", "rack.shape", "Filter type"),
                [i](P &p) -> auto & { return p.bands[i].shape; }, 0, 4, {},
                {text("filter.lowShelf", "Low shelf"), text("filter.peaking", "Peaking"),
                 text("filter.highShelf", "High shelf"), text("filter.lowPass", "Low-pass"),
                 text("filter.highPass", "High-pass")});
        }
        add("outputGainDb", text("control.outputGain", "Output gain:"), &P::outputGainDb, -18, 18, "dB");
        add("highPassHz", text("filter.highPass", "High-pass"), &P::highPassHz, 20, 2000, "Hz");
        add("lowPassHz", text("filter.lowPass", "Low-pass"), &P::lowPassHz, 200, 20000, "Hz");
        add("highPassSlope", text("filter.highPassCaption", "High-pass (HPF)"), &P::highPassSlope, 0, 2, {},
            {QStringLiteral("12 dB/oct"), QStringLiteral("24 dB/oct"), QStringLiteral("48 dB/oct")},
            {12, 24, 48});
        add("lowPassSlope", text("filter.lowPassCaption", "Low-pass (LPF)"), &P::lowPassSlope, 0, 2, {},
            {QStringLiteral("12 dB/oct"), QStringLiteral("24 dB/oct"), QStringLiteral("48 dB/oct")},
            {12, 24, 48});
        add("highPassEnabled",
            text("filter.highPass", "High-pass") + " · " +
                WinJACKNexus::UI::localizedText("patchbay", "rack.enabled", "Enabled"),
            &P::highPassEnabled);
        add("lowPassEnabled",
            text("filter.lowPass", "Low-pass") + " · " +
                WinJACKNexus::UI::localizedText("patchbay", "rack.enabled", "Enabled"),
            &P::lowPassEnabled);
#elif WJN_FX_MODULE_INDEX == 7
        add("decay", text("control.decay", "Decay"), &P::decay, 0.1, 15, "s");
        add("size", text("control.roomSize", "Room size"), &P::size, 0, 100, "%");
        add("preDelayMs", text("control.preDelay", "Pre-delay"), &P::preDelayMs, 0, 150, "ms");
        add("diffusion", text("control.diffusion", "Diffusion"), &P::diffusion, 0, 100, "%");
        add("wet", text("control.wet", "Wet"), &P::wet, 0, 100, "%");
        add("dryDb", text("control.dry", "Dry"), &P::dryDb, -60, 6, "dB");
        add("earlyDb", text("control.level", "Level"), &P::earlyDb, -60, 6, "dB");
        add("earlyTimeMs", text("label.time", "Time"), &P::earlyTimeMs, 1, 150, "ms");
        add("highFreqHz",
            text("section.highDamping", "High damping") + " · " + text("control.cutoff", "Cutoff frequency"),
            &P::highFreqHz, 500, 16000, "Hz");
        add("highDampDb",
            text("section.highDamping", "High damping") + " · " + text("control.attenuation", "Attenuation"),
            &P::highDampDb, -24, 0, "dB");
        add("lowFreqHz",
            text("section.lowDamping", "Low damping") + " · " + text("control.cutoff", "Cutoff frequency"),
            &P::lowFreqHz, 20, 2000, "Hz");
        add("lowDampDb",
            text("section.lowDamping", "Low damping") + " · " + text("control.attenuation", "Attenuation"),
            &P::lowDampDb, -24, 0, "dB");
        add("width", text("control.stereoWidth", "Stereo width:"), &P::width, 0, 200, "%");
        add("outputDb", text("label.outputLevel", "Output level:"), &P::outputDb, -24, 12, "dB");
        add("scene", text("control.reverbType", "Reverb type:"), &P::scene, 0, 6, {},
            {text("scene.room", "Room"), text("scene.hall", "Hall"), text("scene.plate", "Plate"),
             text("scene.church", "Church"), text("scene.studio", "Studio"), text("scene.spring", "Spring"),
             text("preset.custom", "Custom")});
#endif
    }

  public:
    template <class Values, class Commit> const char *request(const char *json, Values &values, Commit commit)
    {
        const auto request = QJsonDocument::fromJson(QByteArray(json)).object();
        const auto op = request.value("op").toString();
        auto respond = [this](QJsonObject data) {
            data.insert("ok", true);
            data.insert("generation", generation_);
            data.insert("revision", 1);
            reply_ = QJsonDocument(data).toJson(QJsonDocument::Compact);
            return reply_.constData();
        };
        if (op == "caps")
        {
            const auto *meta = wjn_fx_meta(0);
            if (!meta)
                return nullptr;
            bind(values);
            return respond({{"protocol", 1},
                            {"format", "Native Fx"},
                            {"editor", true},
                            {"count", int(fields_.size()) * 9},
                            {"plugin", "native/" + QString::fromUtf8(meta->id)},
                            {"name", WinJACKNexus::NativeFx::I18n::text("module.name", meta->name)}});
        }
        if (request.value("generation").toString() != generation_ || fields_.empty())
            return nullptr;
        if (op == "list")
        {
            const int first = request.value("first").toInt(-1);
            const int size = int(fields_.size());
            if (first < 0 || first >= size * 9)
                return nullptr;
            QJsonArray items;
            for (int i = first; i < std::min(size * 9, first + 32); ++i)
                items.append(fields_[i % size].describe(i / size - 1, true));
            return respond({{"items", items}});
        }
        QJsonArray items;
        const auto ids = op == "read" ? request.value("ids").toArray() : QJsonArray{request.value("id")};
        for (const auto &id : ids)
        {
            const auto parts = id.toString().split('/');
            if (parts.size() != 2)
                return nullptr;
            int channel = -1;
            if (parts.front() != "all")
            {
                for (channel = 0; channel < 8; ++channel)
                    if (parts.front() == QLatin1String(channelNames[channel]))
                        break;
                if (channel == 8)
                    return nullptr;
            }
            const auto it = std::find_if(fields_.cbegin(), fields_.cend(),
                                         [&](const auto &item) { return item.key == parts.last(); });
            if (it == fields_.cend())
                return nullptr;
            if (op == "read")
                items.append(it->describe(channel, false));
            else if (op == "set" && it->writable)
            {
                const auto value = request.value("value").toDouble(-1);
                if (!std::isfinite(value) || value < 0 || value > 1)
                    return nullptr;
                it->write(channel, value);
                commit(channel);
                return respond({{"item", it->describe(channel, false)}});
            }
            else if ((op == "begin" || op == "end") && it->writable)
                return respond({});
            else
                return nullptr;
        }
        return respond({{"items", items}});
    }
};
