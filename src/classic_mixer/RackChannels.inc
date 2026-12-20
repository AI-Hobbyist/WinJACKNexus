// SPDX-License-Identifier: AGPL-3.0-only
// UI-thread access to the same state and level snapshot as ClassicMixerWindow.
extern "C" WINJACK_NODE_API const char *wjn_rack_request(WinJACKNexus::Node::INode *node, const char *json)
{
    if (!node || !json)
        return nullptr;
    auto &mixer = *static_cast<ClassicMixerNode *>(node);
    const auto request = QJsonDocument::fromJson(QByteArray(json)).object();
    const auto op = request.value("op").toString();
    const auto &state = mixer.state();
    const int count = int(state.inputs.size());
    if (op == "mix.set")
    {
        const auto index = request.value("index").toInt(-1);
        const auto field = request.value("field").toString();
        const auto value = request.value("value");
        if (index < 0 || index > count + 1)
            return nullptr;
        auto next = state;
        if (field == "fader" && value.isDouble())
        {
            double &fader = index < count    ? next.inputs[index].fader
                            : index == count ? next.masterFader
                                             : next.monitorFader;
            fader = value.toDouble();
        }
        else if (field == "mute" && value.isBool() && index <= count)
        {
            bool &mute = index < count ? next.inputs[index].mute : next.masterMute;
            mute = value.toBool();
        }
        else if (field == "solo" && value.isBool() && index < count)
            next.inputs[index].solo = value.toBool();
        else
            return nullptr;
        return mixer.apply(next, mixer.clientName()) ? R"({"ok":true})" : R"({"ok":false})";
    }
    if (op != "mix.read")
        return nullptr;
    const auto &levels = mixer.levels();
    const auto &peaks = state.postMeter ? levels.post : levels.input;
    QJsonArray channels;
    for (int index = 0; index < count + 2; ++index)
    {
        const bool master = index == count;
        const auto *input = index < count ? &state.inputs[index] : nullptr;
        QJsonObject strip{{"name", input ? input->name : QString{}},
                          {"role", input    ? "input"
                                   : master ? "master"
                                            : "monitor"},
                          {"stereo", !input || input->stereo},
                          {"fader", input    ? input->fader
                                    : master ? state.masterFader
                                             : state.monitorFader},
                          {"l", peaks[index][0]},
                          {"r", peaks[index][1]}};
        if (input || master)
            strip.insert("mute", input ? input->mute : state.masterMute);
        if (input)
            strip.insert("solo", input->solo);
        channels.append(strip);
    }
    thread_local QByteArray reply;
    reply = QJsonDocument(QJsonObject{{"ok", true}, {"channels", channels}}).toJson(QJsonDocument::Compact);
    return reply.constData();
}
