// SPDX-License-Identifier: AGPL-3.0-only
// One plug-in per sandbox. Parameter feedback is exchanged without invoking
// the controller or allocating from either process callback.
class ParameterMailbox
{
  public:
    static constexpr std::size_t capacity = 128;
    static constexpr std::uint64_t empty = UINT64_MAX;
    ParameterMailbox()
    {
        for (auto &slot : slots_)
            slot.store(empty, std::memory_order_relaxed);
    }

    bool put(std::uint32_t id, double normalized) noexcept
    {
        if (!std::isfinite(normalized))
            return false;
        const auto value = static_cast<float>(std::clamp(normalized, 0.0, 1.0));
        std::uint32_t bits{};
        std::memcpy(&bits, &value, sizeof(bits));
        const auto word = (std::uint64_t(id) << 32) | bits;
        for (std::size_t pass = 0; pass < 2; ++pass)
        {
            for (std::size_t i = 0; i < capacity; ++i)
            {
                auto &slot = slots_[(id + i) % capacity];
                auto held = slot.load(std::memory_order_relaxed);
                if ((pass == 0 ? held != empty && (held >> 32) == id : held == empty) &&
                    slot.compare_exchange_strong(held, word, std::memory_order_release))
                    return true;
            }
        }
        overflow.store(true, std::memory_order_release);
        return false;
    }

    template <typename Receive> void drain(Receive receive) noexcept
    {
        for (auto &slot : slots_)
        {
            if (slot.load(std::memory_order_relaxed) == empty)
                continue;
            const auto word = slot.exchange(empty, std::memory_order_acquire);
            if (word == empty)
                continue;
            const auto bits = std::uint32_t(word);
            float value{};
            std::memcpy(&value, &bits, sizeof(value));
            receive(std::uint32_t(word >> 32), value);
        }
    }

    std::atomic<bool> overflow{false};

  private:
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free);
    std::array<std::atomic<std::uint64_t>, capacity> slots_{};
};

struct RackParameter
{
    std::uint32_t id{};
    std::string name, unit, group, text, signature;
    double value{};
    int steps{};
    bool writable{}, list{}, bypass{};
    std::vector<std::string> choices;
    std::optional<std::pair<double, double>> range;
    std::string json(bool metadata) const
    {
        auto result = std::string("{\"id\":") + jsonString(std::to_string(id)) +
                      ",\"value\":" + std::to_string(std::isfinite(value) ? value : 0.0) +
                      ",\"text\":" + jsonString(text);
        if (metadata)
        {
            result += ",\"name\":" + jsonString(name) + ",\"unit\":" + jsonString(unit) +
                      ",\"group\":" + jsonString(group) + ",\"steps\":" + std::to_string(steps) +
                      ",\"signature\":" + jsonString(signature) +
                      ",\"writable\":" + (writable ? "true" : "false") +
                      ",\"list\":" + (list ? "true" : "false") +
                      ",\"bypass\":" + (bypass ? "true" : "false") + ",\"choices\":" + jsonArray(choices);
            if (range && std::isfinite(range->first) && std::isfinite(range->second))
                result +=
                    ",\"min\":" + std::to_string(range->first) + ",\"max\":" + std::to_string(range->second);
        }
        return result + "}";
    }
};

constexpr const char *rackError = "{\"ok\":false,\"protocol\":1}\n";

class RackParameters
{
  public:
    virtual ~RackParameters() = default;
    void presetChanged()
    {
        ++rackRevision;
        gesture.reset();
    }
    virtual std::string rackRequest(std::string_view)
    {
        return rackError;
    }

  protected:
    virtual int rackBypassIndex()
    {
        return -1;
    }
    virtual int rackCount() const
    {
        return 0;
    }
    virtual bool rackRead(int, RackParameter &, bool)
    {
        return false;
    }
    virtual bool rackWrite(std::uint32_t, double)
    {
        return false;
    }
    virtual int rackIndex(std::uint32_t id)
    {
        return id < static_cast<std::uint32_t>(rackCount()) ? int(id) : -1;
    }
    std::string rackIdentity;
    bool rackEditor{};
    bool rackInstrument{};
    std::atomic<std::uint32_t> rackRevision{1};
    std::uint64_t lastWrite{};
    std::optional<std::uint32_t> gesture;

    std::string dispatchRack(std::string_view command)
    {
        std::istringstream stream{std::string(command)};
        stream.imbue(std::locale::classic());
        std::string op;
        stream >> op;
        const int total = rackCount();
        if (total < 0 || total > 1000000)
            return rackError;
        const auto response = std::string("{\"ok\":true,\"protocol\":1,\"revision\":") +
                              std::to_string(rackRevision.load()) +
                              ",\"writes\":" + std::to_string(lastWrite);
        if (op == "caps")
        {
            std::string power;
            RackParameter bypass;
            const int index = rackBypassIndex();
            if (index >= 0 && index < total && rackRead(index, bypass, true) && bypass.bypass &&
                bypass.writable)
                power = ",\"power\":" + bypass.json(true);
            return response + power + ",\"plugin\":" + jsonString(rackIdentity) +
                   ",\"count\":" + std::to_string(total) +
                   ",\"instrument\":" + (rackInstrument ? "true" : "false") +
                   ",\"editor\":" + (rackEditor ? "true" : "false") + "}\n";
        }
        if (op == "list" || op == "read")
        {
            const bool metadata = op == "list";
            int start{}, limit = 24;
            if (metadata &&
                (!(stream >> start >> limit) || start < 0 || start > total || limit < 1 || limit > 64))
                return rackError;
            std::string rows;
            int returned = 0;
            while (returned < limit)
            {
                int index = start + returned;
                if (metadata && index >= total)
                    break;
                if (!metadata)
                {
                    std::uint32_t id{};
                    if (!(stream >> id))
                        break;
                    index = rackIndex(id);
                }
                RackParameter parameter;
                if (index < 0 || !rackRead(index, parameter, metadata))
                    return rackError;
                const auto row = parameter.json(metadata);
                if (row.size() > 7370)
                    return rackError;
                if (rows.size() + row.size() > 7370)
                    break;
                if (!rows.empty())
                    rows += ',';
                rows += row;
                ++returned;
            }
            return response + ",\"items\":[" + rows + "],\"next\":" + std::to_string(start + returned) +
                   "}\n";
        }
        std::uint32_t id{};
        if (!(stream >> id))
            return rackError;
        if (op == "end")
        {
            if (gesture == id)
                gesture.reset();
            return response + "}\n";
        }
        const int index = rackIndex(id);
        RackParameter parameter;
        if (index < 0 || !rackRead(index, parameter, true) || !parameter.writable)
            return rackError;
        if (op == "begin")
        {
            gesture = id;
            return response + "}\n";
        }
        double value{};
        std::uint64_t serial{};
        if (op != "set" || !(stream >> value >> serial) || !std::isfinite(value) || value < 0 || value > 1 ||
            !serial || serial <= sequence_)
            return rackError;
        if (parameter.steps > 0)
            value = std::round(value * parameter.steps) / parameter.steps;
        if (!rackWrite(id, value))
            return rackError;
        sequence_ = serial;
        ++lastWrite;
        if (!rackRead(index, parameter, false))
            return rackError;
        return "{\"ok\":true,\"protocol\":1,\"sequence\":" + std::to_string(serial) +
               ",\"writes\":" + std::to_string(lastWrite) + ",\"item\":" + parameter.json(false) + "}\n";
    }

  private:
    std::uint64_t sequence_{};
};
