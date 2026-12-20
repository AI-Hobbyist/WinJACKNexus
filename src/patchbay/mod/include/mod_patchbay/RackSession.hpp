// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <mod_patchbay/PatchbayCanvas.hpp>
#include <mod_patchbay/RackFan.hpp>
#include <WinJACKNexus/UI/Controls.hpp>
#include <QElapsedTimer>
#include <QPointer>
#include <compare>
#include <map>
#include <memory>
#include <set>
#include <span>
#include <tuple>

namespace WinJACKNexus::Patchbay::Rack
{
using Id = std::string;
using Canvases = std::map<Id, QPointer<PatchbayCanvas>>;

// A junction can have the same port ID on both sides. Its containing graph
// determines which side is occupied and where a connection must be committed.
struct Endpoint
{
    Id context;
    Id port;
    auto operator<=>(const Endpoint &) const = default;
};

struct Wire
{
    Endpoint source;
    Endpoint target;
    bool alive = true;
    bool operator==(const Wire &) const = default;
};

struct Socket
{
    Endpoint key;
    QString label;
    Core::PortKind kind = Core::PortKind::audio;
    bool output{};
    bool online = true;
    Id meterPort;
    QString shortLabel;
    QString portName;
    bool operator==(const Socket &) const = default;
};

struct Device
{
    Id id;
    QString name;
    QString category;
    QString plugin;
    bool online = true;
    bool editor{};
    bool splitter{};
    bool sum{};
    std::vector<Socket> sockets;
    DeviceLayout layout;
    QString deckId;
    bool operator==(const Device &) const = default;
};

struct Cabinet
{
    Id context;
    QString path;
    QString name;
    int depth{};
    Device boundary;
    std::vector<Device> devices;
    bool operator==(const Cabinet &) const = default;
};

struct Module
{
    Id context;
    Id id;
    QString name;
    QString category;
    QString plugin;
    bool online = true;
    bool editor{};
    bool splitter{};
    bool sum{};
    std::vector<Core::PortInfo> savedPorts;
    QString deckId;
};

struct Clock
{
    bool connected{};
    int sampleRate{};
    int frames{};
};

class MOD_PATCHBAY_API Session final : public QObject
{
  public:
    Session(PatchbayCanvas *main, std::shared_ptr<Canvases> children, QObject *parent);
    std::function<std::vector<Module>()> modules;
    std::function<void(const Id &, const Id &)> showGraph;
    void populateDeviceMenu(QMenu &menu, const Id &context) const;
    std::function<bool(const Id &, const Id &)> showEditor;
    std::function<QJsonObject(const Id &, const Id &, const QJsonObject &)> request;
    std::function<float(const Id &, const Id &)> readPeak;
    std::function<bool(const Id &, const Id &, bool)> applyMute;
    struct Reading
    {
        UI::Controls::MeterBallistics meter;
        qint64 lastBlock = -1;
        qint64 lastUpdate = -1;
        qint64 activityUntil{};
        bool active{};
        float heldPeak{};
        float latestPeak{-1.0f};
    };
    const Reading *reading(const Id &context, const Id &port, std::span<const Socket *const> group = {});
    double fanAngle(const Id &context, const Device &device, bool powered = true);
    int estimatedCurrent(const Id &context, const Device &device, const QString &worker);
    std::function<Clock()> clock;
    std::function<void(const Id &, bool)> openWindow;

    // Called on the GUI thread. The revision is shared by all rack windows.
    void refresh();
    uint64_t revision() const noexcept
    {
        return revision_;
    }
    uint64_t generation() const noexcept
    {
        return generation_;
    }
    const std::vector<Cabinet> &cabinets() const noexcept
    {
        return cabinets_;
    }
    const std::vector<Wire> &wires() const noexcept
    {
        return wires_;
    }
    const Socket *socket(const Endpoint &key) const;
    const Device *device(const Id &context, const Id &client) const;
    const Wire *connection(const Endpoint &key) const;
    bool conflict(const Endpoint &key) const
    {
        return conflicts_.contains(key);
    }
    QString describe(const Endpoint &key) const;
    void setLayout(const Id &context, const Id &client, const DeviceLayout &layout);
    bool setMuted(const Id &context, const Id &client, bool muted);
    void moveDevice(const Id &context, const Id &client, int index);
    void watch(PatchbayCanvas *graph);
    bool canConnect(const Endpoint &source, const Endpoint &target) const;
    bool patch(const Wire &edge, bool connect);
    bool undo(bool redo = false);
    void invalidate();

    PatchbayCanvas *canvas(const Id &context) const;

  private:
    void visit(PatchbayCanvas *owner, const QString &path, int depth, const std::vector<Module> &nodes);
    void collectWires(PatchbayCanvas *graph);
    QPointer<PatchbayCanvas> main_;
    std::shared_ptr<Canvases> children_;
    uint64_t generation_{};
    uint64_t revision_{};
    QElapsedTimer time_;
    std::map<std::pair<Endpoint, bool>, Reading> readings_;
    std::vector<float> groupPeaks_;
    std::map<Endpoint, FanMotion> fans_;
    double signalStrength(const Id &context, const Device &device, bool midi);
    struct SupplyReading
    {
        QString worker;
        SignalWindow signal;
        qint64 lastSignal{-1};
        qint64 nextDisplay{}, nextSample{};
        double elapsedMs{}, cpuMs{}, processLoad{};
        int milliamps{};
    };
    std::map<Endpoint, SupplyReading> supply_;
    std::map<Id, std::pair<QPointer<PatchbayCanvas>, uint64_t>> observed_;
    std::vector<Cabinet> cabinets_;
    std::vector<Wire> wires_;
    std::map<Endpoint, const Socket *> sockets_;
    std::map<Endpoint, QString> descriptions_;
    std::map<Endpoint, size_t> occupied_;
    std::set<Endpoint> conflicts_;
    struct Edit
    {
        Wire wire;
        bool connect;
        QPointer<PatchbayCanvas> owner;
    };
    std::vector<Edit> undo_;
    std::vector<Edit> redo_;
};
}
