/*
 * This file is part of WinJACKNexus.
 *
 * WinJACKNexus is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Affero General Public License as published
 * by the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * WinJACKNexus is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU Affero General Public License for more details.
 *
 * SPDX-License-Identifier: AGPL-3.0-only
 */
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <mod_patchbay/PatchbayCanvas.hpp>
#include <mod_patchbay/ProjectStateCodec.hpp>
#include <mod_patchbay/RackArchive.hpp>
#include <mod_patchbay/RackText.hpp>
#include <mod_patchbay/RackMigration.hpp>
#include "Service.hpp"
#include <mod_patchbay/LocalizedDialogs.hpp>

#include <WinJACKNexus/Audio/JackApi.hpp>
#include <WinJACKNexus/Audio/JackClient.hpp>
#include <WinJACKNexus/Common/GraphicsView.hpp>
#include <WinJACKNexus/UI/Controls.hpp>
#include <WinJACKNexus/UI/LocalizedText.hpp>
#include <WinJACKNexus/UI/ThemeCore.hpp>
#include <WinJACKNexus/UI/RackStyle.hpp>
#include <WinJACKNexus/UI/ThemeBackground.hpp>
#include <WinJACKNexus/UI/ThemeManager.hpp>

#include <QApplication>
#include <QDesktopServices>
#include <QContextMenuEvent>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGraphicsObject>
#include <QGraphicsPathItem>
#include <QGraphicsScene>
#include <QGraphicsSceneMouseEvent>
#include <QInputDialog>
#include <QKeyEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QMouseEvent>
#include <QMimeData>
#include <QClipboard>
#include <QUrl>
#include <QSettings>
#include <QMap>
#include <QSet>
#include <QSaveFile>
#include <QSignalBlocker>
#include <QScopedValueRollback>
#include <QTimer>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>
#include <QScrollBar>
#include <QWheelEvent>

#include <Windows.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace
{

QString canvasText(const char *key, const char *english, const QVariantMap &arguments = {})
{
    return WinJACKNexus::UI::localizedText("patchbay", key, english, arguments);
}
QAction *canvasAction(QMenu &menu, const char *key, const char *english)
{
    auto *action = menu.addAction(canvasText(key, english));
    action->setData(QString::fromUtf8(key));
    WinJACKNexus::UI::bindLocalizedText(action, "text", "patchbay", key, english);
    return action;
}

using namespace WinJACKNexus::Patchbay::Core;

constexpr qreal kMinimumNodeWidth = 220.0;
constexpr qreal kHeaderHeight = 34.0;
constexpr qreal kPortHeight = 26.0;
constexpr qreal kCanvasExtent = 1'000'000.0;
constexpr auto kModuleNodeMimeType = "application/x-winjacknexus-module-node";
constexpr auto kVstNodeMimeType = "application/x-winjacknexus-vst-node";
constexpr auto kSubGraphNodeMimeType = "application/x-winjacknexus-subgraph-node";
constexpr auto kInterfaceNodeMimeType = "application/x-winjacknexus-interface-node";

template <typename Item, typename Key, typename Equal>
bool containsSameItems(const std::vector<Item> &left, const std::vector<Item> &right, Key key,
                       Equal equal)
{
    if (left.size() != right.size())
        return false;

    std::unordered_map<std::string, const Item *> rightByKey;
    rightByKey.reserve(right.size());
    for (const auto &item : right)
    {
        if (!rightByKey.emplace(key(item), &item).second)
            return false;
    }
    for (const auto &item : left)
    {
        const auto match = rightByKey.find(key(item));
        if (match == rightByKey.cend() || !equal(item, *match->second))
            return false;
        rightByKey.erase(match);
    }
    return true;
}

bool hasSameRenderableGraph(const Snapshot &left, const Snapshot &right)
{
    const auto clientsEqual = [](const ClientInfo &first, const ClientInfo &second) {
        return first.id == second.id && first.name == second.name && first.alias == second.alias &&
               first.iconName == second.iconName && first.uri == second.uri &&
               first.x == second.x && first.y == second.y && first.split == second.split &&
               first.alive == second.alive;
    };
    const auto portsEqual = [](const PortInfo &first, const PortInfo &second) {
        return first.id == second.id && first.clientId == second.clientId &&
               first.name == second.name && first.alias == second.alias &&
               first.kind == second.kind && first.direction == second.direction &&
               first.groupHints == second.groupHints && first.ordinal == second.ordinal &&
               first.alive == second.alive;
    };
    const auto connectionsEqual = [](const ConnectionInfo &first, const ConnectionInfo &second) {
        return first.sourcePortId == second.sourcePortId &&
               first.destinationPortId == second.destinationPortId && first.alive == second.alive;
    };
    const auto connectionKey = [](const ConnectionInfo &connection) {
        return connection.sourcePortId + '\0' + connection.destinationPortId;
    };

    return containsSameItems(
               left.clients, right.clients,
               [](const ClientInfo &client) -> const std::string & { return client.id; },
               clientsEqual) &&
           containsSameItems(
               left.ports, right.ports,
               [](const PortInfo &port) -> const std::string & { return port.id; }, portsEqual) &&
           containsSameItems(left.connections, right.connections, connectionKey, connectionsEqual);
}

QJsonObject meterbridgeProjectStateFromService()
{
    const auto module = GetModuleHandleW(L"mod_meterbrigde.dll");
    using GetProjectState = const char *(*)();
    const auto getProjectState =
        module == nullptr ? nullptr
                          : reinterpret_cast<GetProjectState>(
                                GetProcAddress(module, "wjn_meterbridge_project_state_json"));
    if (getProjectState == nullptr)
        return {};
    const auto *json = getProjectState();
    if (json == nullptr)
        return {};
    QJsonParseError error;
    const auto document = QJsonDocument::fromJson(QByteArray(json), &error);
    return error.error == QJsonParseError::NoError && document.isObject() ? document.object()
                                                                          : QJsonObject{};
}

bool readModuleNodeMimeData(const QMimeData *mimeData, QString &modulePath, std::uint32_t &index)
{
    if (mimeData == nullptr || !mimeData->hasFormat(kModuleNodeMimeType))
        return false;

    const auto payload = mimeData->data(kModuleNodeMimeType);
    const auto separator = payload.lastIndexOf('\n');
    bool validIndex = false;
    index = payload.mid(separator + 1).toUInt(&validIndex);
    modulePath = QString::fromUtf8(payload.left(separator));
    return separator > 0 && validIndex && !modulePath.isEmpty();
}

bool readVstNodeMimeData(const QMimeData *mimeData, QString &modulePath, std::uint32_t &index,
                         QString &settingsJson)
{
    if (mimeData == nullptr || !mimeData->hasFormat(kVstNodeMimeType))
        return false;

    const auto payload = mimeData->data(kVstNodeMimeType);
    const auto firstSeparator = payload.indexOf('\n');
    const auto secondSeparator = payload.indexOf('\n', firstSeparator + 1);
    if (firstSeparator <= 0 || secondSeparator <= firstSeparator + 1)
        return false;
    bool validIndex = false;
    index =
        payload.mid(firstSeparator + 1, secondSeparator - firstSeparator - 1).toUInt(&validIndex);
    modulePath = QString::fromUtf8(payload.left(firstSeparator));
    settingsJson = QString::fromUtf8(payload.mid(secondSeparator + 1));
    return validIndex && !modulePath.isEmpty() && !settingsJson.isEmpty();
}

bool readSubGraphNodeMimeData(const QMimeData *mimeData, QString &name)
{
    if (mimeData == nullptr || !mimeData->hasFormat(kSubGraphNodeMimeType))
        return false;
    name = QString::fromUtf8(mimeData->data(kSubGraphNodeMimeType)).trimmed();
    return !name.isEmpty();
}

bool readInterfaceNodeMimeData(const QMimeData *mimeData, QString &type)
{
    if (mimeData == nullptr || !mimeData->hasFormat(kInterfaceNodeMimeType))
        return false;
    type = QString::fromUtf8(mimeData->data(kInterfaceNodeMimeType)).trimmed();
    return !type.isEmpty();
}

struct CanvasTheme final
{
    QColor background;
    QColor nodeBackground;
    QColor nodeHeader;
    QColor nodeBorder;
    QColor nodeSelectedBorder;
    QColor text;
    QColor separator;
    QColor audio;
    QColor midi;
    QColor cv;
    QColor osc;
    QColor unknown;
};

QString themeValue(const QString &stylesheet, const QString &name)
{
    const QRegularExpression expression(
        QStringLiteral(R"(/\*\s*%1\s*:\s*(#[0-9a-fA-F]{6})\s*\*/)").arg(name));
    const auto match = expression.match(stylesheet);
    return match.hasMatch() ? match.captured(1) : QString();
}

CanvasTheme loadCanvasTheme(const QString &stylesheet, bool light)
{
    const QString prefix = light ? QStringLiteral("light") : QStringLiteral("dark");
    const auto color = [&stylesheet, &prefix](const QString &name) {
        return QColor(themeValue(stylesheet, prefix + QLatin1Char('.') + name));
    };
    return {color(QStringLiteral("canvas")),
            color(QStringLiteral("node")),
            color(QStringLiteral("header")),
            color(QStringLiteral("border")),
            color(QStringLiteral("selected-border")),
            color(QStringLiteral("text")),
            color(QStringLiteral("separator")),
            color(QStringLiteral("audio")),
            color(QStringLiteral("midi")),
            color(QStringLiteral("cv")),
            color(QStringLiteral("osc")),
            color(QStringLiteral("unknown"))};
}

CanvasTheme &activeCanvasTheme()
{
    static CanvasTheme theme;
    return theme;
}

QColor patchbayColor(const QString &role, const QColor &fallback)
{
    return WinJACKNexus::UI::Controls::themeTokenColor(QStringLiteral("patchbay"), role, fallback);
}

QColor portColor(PortKind kind, Direction direction)
{
    const auto &theme = activeCanvasTheme();
    switch (kind)
    {
    case PortKind::audio:
        return patchbayColor(direction == Direction::input
                                 ? QStringLiteral("node-port-audio-input-color")
                                 : QStringLiteral("node-port-audio-output-color"),
                             theme.audio);
    case PortKind::midi:
        return patchbayColor(direction == Direction::input
                                 ? QStringLiteral("node-port-midi-input-color")
                                 : QStringLiteral("node-port-midi-output-color"),
                             theme.midi);
    case PortKind::cv:
        return theme.cv;
    case PortKind::osc:
        return theme.osc;
    default:
        return theme.unknown;
    }
}

QColor wireColor(PortKind kind, const QString &state = QStringLiteral("color"))
{
    const auto &theme = activeCanvasTheme();
    if (kind == PortKind::audio || kind == PortKind::midi)
    {
        const auto role =
            QStringLiteral("node-wire-%1-")
                .arg(kind == PortKind::audio ? QStringLiteral("audio") : QStringLiteral("midi"));
        const auto normal = patchbayColor(role + QStringLiteral("color"),
                                          kind == PortKind::audio ? theme.audio : theme.midi);
        return state == QStringLiteral("color")
                   ? normal
                   : patchbayColor(
                         role + state,
                         state == QStringLiteral("invalid")
                             ? normal.darker(170)
                             : normal.lighter(state == QStringLiteral("selected") ? 150 : 125));
    }
    return portColor(kind, Direction::output);
}

QString portKindName(PortKind kind)
{
    switch (kind)
    {
    case PortKind::audio:
        return QStringLiteral("audio");
    case PortKind::midi:
        return QStringLiteral("midi");
    case PortKind::cv:
        return QStringLiteral("cv");
    case PortKind::osc:
        return QStringLiteral("osc");
    default:
        return QStringLiteral("unknown");
    }
}

PortKind portKindFromName(const QString &name)
{
    if (name == QStringLiteral("audio"))
        return PortKind::audio;
    if (name == QStringLiteral("midi"))
        return PortKind::midi;
    if (name == QStringLiteral("cv"))
        return PortKind::cv;
    if (name == QStringLiteral("osc"))
        return PortKind::osc;
    return PortKind::unknown;
}

QString directionName(Direction direction)
{
    return direction == Direction::input    ? QStringLiteral("input")
           : direction == Direction::output ? QStringLiteral("output")
                                            : QStringLiteral("unknown");
}

Direction directionFromName(const QString &name)
{
    return name == QStringLiteral("input")    ? Direction::input
           : name == QStringLiteral("output") ? Direction::output
                                              : Direction::unknown;
}

QJsonArray savePorts(const std::vector<PortInfo> &records)
{
    QJsonArray ports;
    for (const auto &port : records)
    {
        ports.append(QJsonObject{{QStringLiteral("id"), QString::fromStdString(port.id)},
                                 {QStringLiteral("client"), QString::fromStdString(port.clientId)},
                                 {QStringLiteral("name"), QString::fromStdString(port.name)},
                                 {QStringLiteral("alias"), QString::fromStdString(port.alias)},
                                 {QStringLiteral("kind"), portKindName(port.kind)},
                                 {QStringLiteral("direction"), directionName(port.direction)},
                                 {QStringLiteral("ordinal"), static_cast<int>(port.ordinal)},
                                 {QStringLiteral("alive"), port.alive}});
    }
    return ports;
}

bool readPorts(const QJsonArray &records, std::vector<PortInfo> &ports)
{
    for (const auto &value : records)
    {
        const auto item = value.toObject();
        PortInfo port;
        port.id = item.value(QStringLiteral("id")).toString().toStdString();
        port.clientId = item.value(QStringLiteral("client")).toString().toStdString();
        port.name = item.value(QStringLiteral("name")).toString().toStdString();
        if (port.id.empty() || port.clientId.empty() || port.name.empty())
            return false;
        port.alias = item.value(QStringLiteral("alias")).toString().toStdString();
        port.kind = portKindFromName(item.value(QStringLiteral("kind")).toString());
        port.direction = directionFromName(item.value(QStringLiteral("direction")).toString());
        port.ordinal = static_cast<std::uint32_t>(item.value(QStringLiteral("ordinal")).toInt());
        port.alive = item.value(QStringLiteral("alive")).toBool(true);
        ports.push_back(std::move(port));
    }
    return true;
}

bool clientCanSplit(const Snapshot &snapshot, const std::string &clientId)
{
    bool hasInput = false;
    bool hasOutput = false;
    for (const auto &port : snapshot.ports)
    {
        if (port.clientId != clientId)
            continue;
        hasInput = hasInput || port.direction == Direction::input;
        hasOutput = hasOutput || port.direction == Direction::output;
    }
    return hasInput && hasOutput;
}

std::string_view jackClientName(std::string_view portId)
{
    const auto separator = portId.find(':');
    return separator == std::string_view::npos ? portId : portId.substr(0, separator);
}

bool sharesJackClient(const PortInfo &left, const PortInfo &right)
{
    return jackClientName(left.id) == jackClientName(right.id);
}

class CanvasNode final : public QGraphicsObject
{
  public:
    CanvasNode(ClientInfo client, std::vector<PortInfo> ports,
               std::function<void(const std::string &, const QPointF &)> portPressed,
               std::function<void(const QPointF &)> portDragged,
               std::function<void(const QPointF &)> portReleased,
               std::function<void()> doubleClicked = {})
        : client_(std::move(client)), ports_(std::move(ports)),
          portPressed_(std::move(portPressed)), portDragged_(std::move(portDragged)),
          portReleased_(std::move(portReleased)), doubleClicked_(std::move(doubleClicked))
    {
        std::sort(ports_.begin(), ports_.end(), [](const PortInfo &left, const PortInfo &right) {
            return left.ordinal < right.ordinal;
        });
        for (std::size_t index = 0; index < ports_.size(); ++index)
        {
            if (ports_[index].direction == Direction::input)
                inputs_.push_back(index);
            else if (ports_[index].direction == Direction::output)
                outputs_.push_back(index);
        }
        const auto widths = labelWidths(client_, ports_);
        inputLabelWidth_ = widths.input;
        outputLabelWidth_ = widths.output;
        nodeWidth_ = widths.node;
        setFlag(ItemIsSelectable);
        setFlag(ItemIsMovable);
        // Saved offline positions can overlap a live socket in an older project.
        if (!client_.alive)
            setZValue(-0.25);
        setToolTip(QString::fromStdString(client_.alias.empty() ? client_.name : client_.alias));
    }

    QRectF boundingRect() const override
    {
        return {0.0, 0.0, nodeWidth_,
                kHeaderHeight +
                    std::max({std::size_t{1}, inputs_.size(), outputs_.size()}) * kPortHeight};
    }

    static qreal preferredWidth(const ClientInfo &client, const std::vector<PortInfo> &ports)
    {
        return labelWidths(client, ports).node;
    }
    void setDisplayTitle(const QString &title)
    {
        prepareGeometryChange();
        client_.alias = title.toStdString();
        const auto widths = labelWidths(client_, ports_);
        inputLabelWidth_ = widths.input;
        outputLabelWidth_ = widths.output;
        nodeWidth_ = widths.node;
        setToolTip(title);
        update();
    }

    QPointF portPosition(const std::string &portId) const
    {
        const auto port =
            std::find_if(ports_.cbegin(), ports_.cend(),
                         [&portId](const PortInfo &item) { return item.id == portId; });
        if (port == ports_.cend())
            return scenePos();

        const auto portIndex = static_cast<std::size_t>(std::distance(ports_.cbegin(), port));
        const auto &directionPorts = port->direction == Direction::input ? inputs_ : outputs_;
        const auto row = static_cast<qreal>(
            std::distance(directionPorts.cbegin(),
                          std::find(directionPorts.cbegin(), directionPorts.cend(), portIndex)));
        const qreal x = port->direction == Direction::input ? 0.0 : nodeWidth_;
        return mapToScene({x, kHeaderHeight + (row + 0.5) * kPortHeight});
    }

    std::string portIdAt(const QPointF &scenePosition) const
    {
        const auto position = mapFromScene(scenePosition);
        if (position.y() < kHeaderHeight)
            return {};
        const auto row =
            static_cast<std::ptrdiff_t>(std::floor((position.y() - kHeaderHeight) / kPortHeight));
        if (row < 0)
            return {};
        if (position.x() <= 12.0 && row < static_cast<std::ptrdiff_t>(inputs_.size()))
            return ports_[inputs_[static_cast<std::size_t>(row)]].id;
        if (position.x() >= nodeWidth_ - 12.0 && row < static_cast<std::ptrdiff_t>(outputs_.size()))
            return ports_[outputs_[static_cast<std::size_t>(row)]].id;
        return {};
    }

    bool containsPort(const std::string &portId) const
    {
        return std::any_of(ports_.cbegin(), ports_.cend(),
                           [&portId](const PortInfo &port) { return port.id == portId; });
    }

    void setThemeScope(QString scope)
    {
        themeScope_ = std::move(scope);
    }
    void setInstanceColor(const QColor &color)
    {
        instanceColor_ = color;
        update();
    }

    void paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *) override
    {
        namespace Controls = WinJACKNexus::UI::Controls;
        const auto &theme = activeCanvasTheme();
        const auto color = [this](const QString &role, const QColor &fallback) {
            const auto base = patchbayColor(role, fallback);
            return themeScope_.isEmpty() ? base
                                         : Controls::themeTokenColor(themeScope_, role, base);
        };
        const auto bounds = boundingRect();
        const bool selected = isSelected();
        painter->setRenderHint(QPainter::Antialiasing);
        const auto border = selected ? color(QStringLiteral("node-card-selected-border"), theme.nodeSelectedBorder)
                                     : color(QStringLiteral("node-card-border"), theme.nodeBorder);
        if (!client_.alive)
            painter->setOpacity(painter->opacity() * PatchbayCanvas::offlineNodeOpacity());
        Controls::drawSurface(
            *painter, bounds, color(QStringLiteral("node-card-background"), theme.nodeBackground),
            client_.alive ? border : QColor{}, 6.0, selected ? 2.0 : 1.0);

        const auto headerColor =
            instanceColor_.isValid()
                ? instanceColor_
                : color(QStringLiteral("node-title-background"), theme.nodeHeader);
        Controls::drawSurface(*painter, QRectF(0.0, 0.0, nodeWidth_, kHeaderHeight), headerColor,
                              {}, 6.0);
        Controls::drawSurface(*painter, QRectF(0.0, kHeaderHeight - 6.0, nodeWidth_, 6.0),
                              headerColor, {}, 0.0);

        if (!client_.alive)
        {
            painter->setBrush(Qt::NoBrush);
            painter->setPen(QPen(border, selected ? 2.0 : 1.0, Qt::DashLine));
            painter->drawRoundedRect(bounds, 6.0, 6.0);
        }
        QFont titleFont = QApplication::font();
        titleFont.setPointSize(10);
        titleFont.setWeight(QFont::DemiBold);
        const QString title =
            QString::fromStdString(client_.alias.empty() ? client_.name : client_.alias);
        Controls::drawText(*painter, QRectF(12.0, 0.0, nodeWidth_ - 24.0, kHeaderHeight),
                           QFontMetrics(titleFont).elidedText(title, Qt::ElideRight,
                                                              static_cast<int>(nodeWidth_ - 24.0)),
                           titleFont, color(QStringLiteral("node-title-text"), theme.text),
                           Qt::AlignVCenter | Qt::AlignLeft);

        QFont portFont = QApplication::font();
        portFont.setPointSize(9);
        const auto drawPort = [this, painter, &theme, &portFont, &color](const PortInfo &port,
                                                                         qreal row, bool input) {
            const QColor pinColor = portColor(port.kind, port.direction);
            painter->setPen(
                QPen(color(QStringLiteral("node-port-separator"), theme.separator), 1.0));
            painter->drawLine(QPointF(8.0, row), QPointF(nodeWidth_ - 8.0, row));
            const qreal pinX = input ? 0.0 : nodeWidth_;
            Controls::drawMarker(*painter, QPointF(pinX, row + kPortHeight / 2.0), 5.5, pinColor);
            const QString name =
                QString::fromStdString(port.alias.empty() ? port.name : port.alias);
            const QRectF labelBounds =
                input ? QRectF(12.0, row + 3.0, inputLabelWidth_, kPortHeight - 6.0)
                      : QRectF(nodeWidth_ - outputLabelWidth_ - 12.0, row + 3.0, outputLabelWidth_,
                               kPortHeight - 6.0);
            const auto labelRole =
                port.kind == PortKind::audio  ? QStringLiteral("node-port-label-audio-background")
                : port.kind == PortKind::midi ? QStringLiteral("node-port-label-midi-background")
                                              : QStringLiteral("node-port-label-background");
            Controls::drawSurface(*painter, labelBounds, color(labelRole, pinColor.darker(150)), {},
                                  3.0);
            const QRectF textBounds = labelBounds.adjusted(5.0, 0.0, -5.0, 0.0);
            const auto labelText = color(QStringLiteral("node-port-label-text"), theme.text);
            const auto textRole =
                port.kind == PortKind::audio  ? QStringLiteral("node-port-label-audio-text")
                : port.kind == PortKind::midi ? QStringLiteral("node-port-label-midi-text")
                                              : QStringLiteral("node-port-label-text");
            Controls::drawText(*painter, textBounds, name, portFont, color(textRole, labelText),
                               Qt::AlignVCenter | (input ? Qt::AlignLeft : Qt::AlignRight));
        };
        const auto rowCount = std::max(inputs_.size(), outputs_.size());
        for (std::size_t index = 0; index < rowCount; ++index)
        {
            const qreal row = kHeaderHeight + static_cast<qreal>(index) * kPortHeight;
            if (index < inputs_.size())
                drawPort(ports_[inputs_[index]], row, true);
            if (index < outputs_.size())
                drawPort(ports_[outputs_[index]], row, false);
        }
    }

  protected:
    void mousePressEvent(QGraphicsSceneMouseEvent *event) override
    {
        if (client_.alive && event->button() == Qt::LeftButton &&
            (event->pos().x() <= 12.0 || event->pos().x() >= nodeWidth_ - 12.0))
        {
            const auto row = static_cast<std::ptrdiff_t>(
                std::floor((event->pos().y() - kHeaderHeight) / kPortHeight));
            if (row >= 0)
            {
                const bool onInputPin =
                    event->pos().x() <= 12.0 && row < static_cast<std::ptrdiff_t>(inputs_.size());
                const bool onOutputPin = event->pos().x() >= nodeWidth_ - 12.0 &&
                                         row < static_cast<std::ptrdiff_t>(outputs_.size());
                if (onInputPin || onOutputPin)
                {
                    const auto &port = ports_[onInputPin ? inputs_[static_cast<std::size_t>(row)]
                                                         : outputs_[static_cast<std::size_t>(row)]];
                    pressedPortId_ = port.id;
                    portPressed_(port.id, mapToScene(event->pos()));
                    event->accept();
                    return;
                }
            }
        }
        QGraphicsObject::mousePressEvent(event);
    }

    void mouseMoveEvent(QGraphicsSceneMouseEvent *event) override
    {
        if (event->buttons() & Qt::LeftButton && !pressedPortId_.empty())
        {
            portDragged_(mapToScene(event->pos()));
            event->accept();
            return;
        }
        QGraphicsObject::mouseMoveEvent(event);
    }

    void mouseReleaseEvent(QGraphicsSceneMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton && !pressedPortId_.empty())
        {
            portReleased_(mapToScene(event->pos()));
            pressedPortId_.clear();
            event->accept();
            return;
        }
        QGraphicsObject::mouseReleaseEvent(event);
    }

    void mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton && doubleClicked_)
        {
            doubleClicked_();
            event->accept();
            return;
        }
        QGraphicsObject::mouseDoubleClickEvent(event);
    }

  private:
    struct LabelWidths final
    {
        qreal input = 0.0;
        qreal output = 0.0;
        qreal node = kMinimumNodeWidth;
    };

    static LabelWidths labelWidths(const ClientInfo &client, const std::vector<PortInfo> &ports)
    {
        QFont portFont = QApplication::font();
        portFont.setPointSize(9);
        const QFontMetrics portMetrics(portFont);
        LabelWidths widths;
        for (const auto &port : ports)
        {
            const auto name = QString::fromStdString(port.alias.empty() ? port.name : port.alias);
            const qreal width = portMetrics.horizontalAdvance(name) + 10.0;
            if (port.direction == Direction::input)
                widths.input = std::max(widths.input, width);
            else if (port.direction == Direction::output)
                widths.output = std::max(widths.output, width);
        }

        // A user title must not stretch the card beyond its port layout.
        // Painting elides it at the existing font size; tooltip retains it.
        widths.node = std::max(kMinimumNodeWidth, widths.input + widths.output + 48.0);
        return widths;
    }

    ClientInfo client_;
    std::vector<PortInfo> ports_;
    std::vector<std::size_t> inputs_;
    std::vector<std::size_t> outputs_;
    std::function<void(const std::string &, const QPointF &)> portPressed_;
    std::function<void(const QPointF &)> portDragged_;
    std::function<void(const QPointF &)> portReleased_;
    std::function<void()> doubleClicked_;
    std::string pressedPortId_;
    qreal inputLabelWidth_ = 0.0;
    qreal outputLabelWidth_ = 0.0;
    qreal nodeWidth_ = kMinimumNodeWidth;
    QString themeScope_;
    QColor instanceColor_;
};

class CanvasConnection final : public QGraphicsPathItem
{
  public:
    CanvasConnection(
        std::string sourcePortId, std::string destinationPortId, PortKind kind,
        std::function<void(const std::string &, const std::string &, const QPointF &)> pressed,
        std::function<void(const QPointF &)> dragged, std::function<void(const QPointF &)> released)
        : sourcePortId_(std::move(sourcePortId)), destinationPortId_(std::move(destinationPortId)),
          kind_(kind), pressed_(std::move(pressed)), dragged_(std::move(dragged)),
          released_(std::move(released))
    {
        setFlag(QGraphicsItem::ItemIsSelectable);
        setAcceptHoverEvents(true);
        setCursor(Qt::PointingHandCursor);
    }

  protected:
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override
    {
        const auto state = isSelected()     ? QStringLiteral("selected")
                           : isUnderMouse() ? QStringLiteral("hover")
                                            : QStringLiteral("color");
        setPen(QPen(wireColor(kind_, state), 2.5, pen().style(), Qt::RoundCap));
        QGraphicsPathItem::paint(painter, option, widget);
    }

    void mousePressEvent(QGraphicsSceneMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton)
        {
            dragging_ = true;
            if (pressed_)
                pressed_(sourcePortId_, destinationPortId_, mapToScene(event->pos()));
            event->accept();
            return;
        }
        QGraphicsPathItem::mousePressEvent(event);
    }

    void mouseMoveEvent(QGraphicsSceneMouseEvent *event) override
    {
        if (dragging_ && (event->buttons() & Qt::LeftButton))
        {
            if (dragged_)
                dragged_(mapToScene(event->pos()));
            event->accept();
            return;
        }
        QGraphicsPathItem::mouseMoveEvent(event);
    }

    void mouseReleaseEvent(QGraphicsSceneMouseEvent *event) override
    {
        if (dragging_ && event->button() == Qt::LeftButton)
        {
            dragging_ = false;
            if (released_)
                released_(mapToScene(event->pos()));
            event->accept();
            return;
        }
        QGraphicsPathItem::mouseReleaseEvent(event);
    }

  private:
    std::string sourcePortId_;
    std::string destinationPortId_;
    PortKind kind_ = PortKind::unknown;
    std::function<void(const std::string &, const std::string &, const QPointF &)> pressed_;
    std::function<void(const QPointF &)> dragged_;
    std::function<void(const QPointF &)> released_;
    bool dragging_ = false;
};

QPainterPath connectionPath(const QPointF &source, const QPointF &destination)
{
    const qreal handle = std::max<qreal>(70.0, std::abs(destination.x() - source.x()) * 0.5);
    QPainterPath path(source);
    path.cubicTo(source + QPointF(handle, 0.0), destination - QPointF(handle, 0.0), destination);
    return path;
}

QSettings patchbaySettings()
{
    return QSettings(QSettings::IniFormat, QSettings::UserScope, QStringLiteral("WinJACKNexus"),
                     QStringLiteral("Patchbay"));
}

QString modulePathForStorage(const QString &modulePath)
{
    if (modulePath.isEmpty())
        return {};
    const auto absoluteModulePath = QFileInfo(modulePath).absoluteFilePath();
    const auto applicationDirectory = QDir(QCoreApplication::applicationDirPath());
    const auto relativeModulePath =
        QDir::cleanPath(applicationDirectory.relativeFilePath(absoluteModulePath));
    return QDir::isAbsolutePath(relativeModulePath)
               ? QDir::fromNativeSeparators(absoluteModulePath)
               : QDir::fromNativeSeparators(relativeModulePath);
}

QString modulePathFromStorage(const QString &storedModulePath)
{
    if (storedModulePath.isEmpty())
        return {};
    const auto normalizedPath = QDir::fromNativeSeparators(storedModulePath);
    if (QDir::isAbsolutePath(normalizedPath))
        return QDir::cleanPath(normalizedPath);
    return QDir::cleanPath(
        QDir(QCoreApplication::applicationDirPath()).absoluteFilePath(normalizedPath));
}

#include "ProjectNodes.inc"
#include "LegacyRecovery.inc"

// Older files did not record ownership on the offline client itself. Require
// both the built-in client identity and the splitter port signature.
std::unordered_set<std::string> pruneRemovedSplitters(
    Snapshot &project, const std::vector<PatchbayProjectModule> &modules)
{
    static const QRegularExpression identity(QStringLiteral(
        R"(^(?:(?:Signal_Splitter|Signal_Sum|MIDI_Distributor|MIDI_Merger)(?:-\d+)?|WJN-(?:Audio|MIDI)-(?:Split|Sum)-\d+)$)"));
    std::unordered_set<std::string> removed;
    for (const auto &client : project.clients)
    {
        if (client.alive || !identity.match(QString::fromStdString(client.id)).hasMatch() ||
            std::any_of(modules.begin(), modules.end(),
                        [&](const auto &module) { return module.clientId == client.id; }))
            continue;
        bool aggregate = false, branch = false, online = false;
        for (const auto &port : project.ports)
        {
            if (port.clientId != client.id)
                continue;
            online |= port.alive;
            aggregate |= port.name.starts_with("In ") || port.name.starts_with("Out ");
            branch |= port.name.starts_with("B") &&
                      (port.name.find(" Out ") != std::string::npos ||
                       port.name.find(" In ") != std::string::npos);
        }
        if (!online && aggregate && branch)
            removed.insert(client.id);
    }
    if (!removed.empty())
    {
        std::erase_if(project.clients, [&](const auto &client) { return removed.contains(client.id); });
        std::erase_if(project.ports, [&](const auto &port) { return removed.contains(port.clientId); });
        std::erase_if(project.connections, [&](const auto &edge) {
            return removed.contains(std::string(jackClientName(edge.sourcePortId))) ||
                   removed.contains(std::string(jackClientName(edge.destinationPortId)));
        });
    }
    return removed;
}
}

#include "RackArchive.inc"

PatchbayCanvas::PatchbayCanvas(QWidget *parent) : PatchbayCanvas(PatchbaySceneContext{}, parent) {}

PatchbayCanvas::PatchbayCanvas(PatchbaySceneContext context, QWidget *parent)
    : QGraphicsView(parent), sceneContext_(std::move(context))
{
    auto *canvasScene = new QGraphicsScene(this);
    canvasScene->setSceneRect(-kCanvasExtent, -kCanvasExtent, kCanvasExtent * 2.0,
                              kCanvasExtent * 2.0);
    setScene(canvasScene);
    setRenderHint(QPainter::Antialiasing);
    WinJACKNexus::Common::configureAcceleratedGraphicsView(*this);
    setBackgroundBrush(activeCanvasTheme().background);
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    connect(canvasScene, &QGraphicsScene::selectionChanged, this, [this] { notifySelection(); });
    if (auto *core = WinJACKNexus::UI::ThemeManager::installedThemeCore())
        connect(core, &WinJACKNexus::UI::ThemeCore::themeChanged, this, [this] { refreshTheme(); });
    refreshTheme();
    if (auto *manager = WinJACKNexus::UI::I18nManager::installed())
        manager->bind(this, [this] {
            for (auto *item : scene()->items())
            {
                const auto display = item->data(5).toMap();
                if (display.isEmpty())
                    continue;
                if (auto *node = dynamic_cast<CanvasNode *>(item))
                    node->setDisplayTitle(
                        canvasText(display.value("key").toByteArray().constData(),
                                   display.value("english").toByteArray().constData(),
                                   display.value("arguments").toMap()));
            }
            updateConnectionPaths();
            viewport()->update();
        });
}

void PatchbayCanvas::drawBackground(QPainter *painter, const QRectF &sceneRect)
{
    QGraphicsView::drawBackground(painter, sceneRect);
    painter->save();
    painter->resetTransform();
    WinJACKNexus::UI::ThemeBackground::paint(*painter, viewport()->rect(),
                                             QStringLiteral("patchbay"));
    painter->restore();
}

void PatchbayCanvas::drawForeground(QPainter *painter, const QRectF &sceneRect)
{
    painter->save();
    painter->resetTransform();
    WinJACKNexus::UI::ThemeBackground::paint(*painter, viewport()->rect(),
                                             QStringLiteral("patchbay"), true);
    painter->restore();
    QGraphicsView::drawForeground(painter, sceneRect);
    if (rightBoxSelecting_)
    {
        painter->save();
        painter->resetTransform();
        const auto rectangle = QRect(rightBoxOrigin_, rightBoxCurrent_).normalized();
        painter->setPen(
            QPen(patchbayColor(QStringLiteral("box-selection-border"), QColor("#43c7a8")), 1.5,
                 Qt::DashLine));
        painter->setBrush(
            patchbayColor(QStringLiteral("box-selection-fill"), QColor(67, 199, 168, 32)));
        painter->drawRect(rectangle);
        painter->restore();
    }
    const auto outer = overviewRect();
    const auto content = QRectF(outer).adjusted(9.0, 9.0, -9.0, -9.0);
    const auto world = overviewWorldBounds();
    const auto mapped = [content, world](const QRectF &sceneBounds) {
        return QRectF(
            content.left() + (sceneBounds.left() - world.left()) / world.width() * content.width(),
            content.top() + (sceneBounds.top() - world.top()) / world.height() * content.height(),
            sceneBounds.width() / world.width() * content.width(),
            sceneBounds.height() / world.height() * content.height());
    };
    painter->save();
    painter->resetTransform();
    painter->setPen(QPen(patchbayColor(QStringLiteral("overview-border"), QColor("#4b5f73")), 1.0));
    painter->setBrush(patchbayColor(QStringLiteral("overview-surface"), QColor("#101820")));
    painter->drawRoundedRect(outer, 4.0, 4.0);
    painter->setClipRect(content);
    painter->setPen(Qt::NoPen);
    painter->setBrush(patchbayColor(QStringLiteral("overview-node"), QColor("#81d4fa")));
    for (const auto *item : scene()->items())
    {
        if (item->data(0).isValid())
            painter->drawRect(mapped(item->sceneBoundingRect()));
    }
    painter->setBrush(Qt::NoBrush);
    painter->setPen(
        QPen(patchbayColor(QStringLiteral("overview-viewport"), QColor("#43c7a8")), 1.5));
    painter->drawRect(overviewViewportRect());
    painter->restore();
}

QRect PatchbayCanvas::overviewRect() const
{
    return {12, qMax(8, viewport()->height() - 124), 184, 112};
}

QRectF PatchbayCanvas::overviewWorldBounds() const
{
    if (overviewPanning_ && overviewDragWorld_.isValid())
        return overviewDragWorld_;
    const auto center = scene()->sceneRect().center();
    const qreal width = qMax(2000.0, viewport()->width() * 4.0);
    const qreal height = qMax(1200.0, viewport()->height() * 4.0);
    QRectF bounds(center.x() - width / 2.0, center.y() - height / 2.0, width, height);
    bounds = bounds.united(mapToScene(viewport()->rect()).boundingRect());
    for (const auto *item : scene()->items())
    {
        if (item->data(0).isValid())
            bounds = bounds.united(item->sceneBoundingRect());
    }
    const qreal margin = qMax(40.0, qMax(bounds.width(), bounds.height()) * 0.08);
    return bounds.adjusted(-margin, -margin, margin, margin);
}

QRectF PatchbayCanvas::overviewViewportRect() const
{
    const auto content = QRectF(overviewRect()).adjusted(9.0, 9.0, -9.0, -9.0);
    const auto world = overviewWorldBounds();
    const auto visible = mapToScene(viewport()->rect()).boundingRect();
    const qreal width =
        qBound(20.0, visible.width() / world.width() * content.width(), content.width());
    const qreal height =
        qBound(14.0, visible.height() / world.height() * content.height(), content.height());
    const qreal centerX =
        content.left() + (visible.center().x() - world.left()) / world.width() * content.width();
    const qreal centerY =
        content.top() + (visible.center().y() - world.top()) / world.height() * content.height();
    return {qBound(content.left(), centerX - width / 2.0, content.right() - width),
            qBound(content.top(), centerY - height / 2.0, content.bottom() - height), width,
            height};
}

QPointF PatchbayCanvas::overviewScenePoint(const QPoint &point) const
{
    const auto content = QRectF(overviewRect()).adjusted(9.0, 9.0, -9.0, -9.0);
    const auto world = overviewWorldBounds();
    const qreal x = qBound(0.0, (point.x() - content.left()) / content.width(), 1.0);
    const qreal y = qBound(0.0, (point.y() - content.top()) / content.height(), 1.0);
    return {world.left() + x * world.width(), world.top() + y * world.height()};
}

const Snapshot &PatchbayCanvas::snapshot() const noexcept
{
    return snapshot_;
}

const PatchbaySceneContext &PatchbayCanvas::sceneContext() const noexcept
{
    return sceneContext_;
}

std::string PatchbayCanvas::nextSubGraphId() const
{
    std::string id;
    for (std::size_t index = 1;; ++index)
    {
        id = "subgraph-" + std::to_string(index);
        if (std::none_of(subGraphNodes_.cbegin(), subGraphNodes_.cend(),
                         [&id](const auto &node) { return node.id == id; }))
            break;
    }
    return id;
}

std::string PatchbayCanvas::addSubGraph(const QString &name, const QPointF &position)
{
    const auto id = nextSubGraphId();

    const auto requestedName = name.trimmed();
    QString displayName = requestedName;
    if (displayName.isEmpty() || displayName == QStringLiteral("Sub Graph"))
    {
        for (std::size_t suffix = 1;; ++suffix)
        {
            const auto candidate = suffix == 1
                                       ? canvasText("graph.defaultName", "Rack")
                                               : canvasText("graph.numberedName", "Rack {number}",
                                                    {{"number", QString::number(suffix)}});
            if (std::none_of(subGraphNodes_.cbegin(), subGraphNodes_.cend(),
                             [&candidate](const auto &node) { return node.name == candidate; }))
            {
                displayName = candidate;
                break;
            }
        }
    }
    subGraphNodes_.push_back({id, displayName, position});
    setSnapshot(snapshot_);
    projectDirty_ = true;
    if (subGraphNodeAddedHandler_)
        subGraphNodeAddedHandler_(id, displayName);
    return isSubGraphNode(id) ? id : std::string{};
}

bool PatchbayCanvas::isSubGraphNode(const std::string &clientId) const noexcept
{
    return std::any_of(subGraphNodes_.cbegin(), subGraphNodes_.cend(),
                       [&clientId](const auto &node) { return node.id == clientId; });
}

QString PatchbayCanvas::subGraphName(const std::string &clientId) const
{
    const auto node = std::find_if(subGraphNodes_.cbegin(), subGraphNodes_.cend(),
                                   [&clientId](const auto &value) { return value.id == clientId; });
    return node == subGraphNodes_.cend() ? QString() : node->name;
}

bool PatchbayCanvas::renameSubGraph(const std::string &clientId, const QString &name)
{
    const auto node = std::find_if(subGraphNodes_.begin(), subGraphNodes_.end(),
                                   [&clientId](const auto &value) { return value.id == clientId; });
    if (node == subGraphNodes_.end())
        return false;

    const auto newName = name.trimmed();
    if (newName.isEmpty() || node->name == newName)
        return false;

    node->name = newName;
    setSnapshot(snapshot_);
    projectDirty_ = true;
    if (subGraphNodeRenamedHandler_)
        subGraphNodeRenamedHandler_(clientId, newName);
    return true;
}

void PatchbayCanvas::setSubGraphInterfaces(const std::string &clientId,
                                           std::vector<PatchbayInterfaceInfo> interfaces)
{
    const auto node = std::find_if(subGraphNodes_.begin(), subGraphNodes_.end(),
                                   [&clientId](const auto &value) { return value.id == clientId; });
    if (node == subGraphNodes_.end())
        return;

    node->interfaces = std::move(interfaces);
    setSnapshot(snapshot_);
}

void PatchbayCanvas::setInterfaceNodes(std::vector<PatchbayInterfaceInfo> nodes)
{
    interfaceNodes_ = std::move(nodes);
    setSnapshot(snapshot_);
}

const std::vector<PatchbaySubGraphInfo> &PatchbayCanvas::subGraphNodes() const noexcept
{
    return subGraphNodes_;
}

const std::vector<PatchbayInterfaceInfo> &PatchbayCanvas::interfaceNodes() const noexcept
{
    return interfaceNodes_;
}

const std::vector<ConnectionInfo> &PatchbayCanvas::logicalConnections() const noexcept
{
    return logicalConnections_;
}

std::vector<ConnectionInfo> PatchbayCanvas::savedLogicalConnections() const
{
    auto result = logicalConnections_;
    result.insert(result.end(), pendingLogicalConnections_.begin(),
                  pendingLogicalConnections_.end());
    return result;
}

std::vector<ConnectionInfo> PatchbayCanvas::projectConnections() const
{
    if (sceneContext_.isSubGraph)
        return savedLogicalConnections();
    auto result = snapshot_.connections;
    for (const auto &pending : savedJackConnections_)
        if (std::none_of(result.begin(), result.end(), [&](const auto &entry) {
                return entry.sourcePortId == pending.sourcePortId &&
                       entry.destinationPortId == pending.destinationPortId;
            }))
            result.push_back(pending);
    return result;
}

qreal PatchbayCanvas::offlineNodeOpacity()
{
    if (const auto *core = WinJACKNexus::UI::ThemeManager::installedThemeCore())
        if (const auto theme = core->snapshot())
        {
            bool ok = false;
            const auto value = theme->value(QStringLiteral(
                "--wjn-theme-module-winjacknexus-patchbay-offline-node-opacity")).toDouble(&ok);
            if (ok)
                return std::clamp(value, 0.0, 1.0);
        }
    return 0.55;
}

void PatchbayCanvas::offlineNodeAction(const std::string &id, bool remove)
{
    if (std::none_of(snapshot_.clients.begin(), snapshot_.clients.end(),
                     [&](const auto &client) { return client.id == id && !client.alive; }))
        return;
    if (remove)
    {
        if (isModuleNode_ && isModuleNode_(id) && removeModuleNode_)
        {
            removeModuleNode_(id);
            return;
        }
        forgetRemovedClient(id);
        setSnapshot(snapshot_);
    }
    if (offlineNodeHandler_)
        offlineNodeHandler_(id, remove);
    if (!remove && sceneContext_.isSubGraph)
    {
        retryPendingLogicalConnections();
        setSnapshot(snapshot_);
    }
}

void PatchbayCanvas::forgetRemovedClient(const std::string &id)
{
    std::unordered_set<std::string> ports;
    for (const auto &port : snapshot_.ports)
        if (port.clientId == id)
            ports.insert(port.id);
    // Pending routes may reference ports no longer present in the latest snapshot.
    for (const auto *edges : {&snapshot_.connections, &savedJackConnections_, &logicalConnections_,
                              &pendingLogicalConnections_})
        for (const auto &edge : *edges)
        {
            if (jackClientName(edge.sourcePortId) == id)
                ports.insert(edge.sourcePortId);
            if (jackClientName(edge.destinationPortId) == id)
                ports.insert(edge.destinationPortId);
        }
    std::erase_if(snapshot_.clients, [&](const auto &client) { return client.id == id; });
    forgetRemovedPorts(ports);
    projectDirty_ = true;
}

void PatchbayCanvas::forgetRemovedPorts(const std::unordered_set<std::string> &ports)
{
    if (ports.empty())
        return;
    const auto removed = [&](const ConnectionInfo &edge) {
        return ports.contains(edge.sourcePortId) || ports.contains(edge.destinationPortId);
    };
    std::erase_if(logicalConnections_, removed);
    std::erase_if(pendingLogicalConnections_, removed);
    std::erase_if(savedJackConnections_, removed);
    std::erase_if(snapshot_.connections, removed);
    std::erase_if(snapshot_.ports, [&](const auto &port) { return ports.contains(port.id); });
    invalidateRack();
}

void PatchbayCanvas::restoreSubGraphNodes(std::vector<PatchbaySubGraphInfo> nodes)
{
    subGraphNodes_ = std::move(nodes);
    setSnapshot(snapshot_);
}

bool PatchbayCanvas::restoreInterfaceNodes(std::vector<PatchbayInterfaceInfo> nodes)
{
    std::vector<PatchbayInterfaceInfo> restored;
    restored.reserve(nodes.size());
    for (auto &node : nodes)
    {
        if (!interfaceNodeAddedHandler_ || !interfaceNodeAddedHandler_(node) || node.portId.empty())
        {
            for (auto iterator = restored.rbegin(); iterator != restored.rend(); ++iterator)
            {
                if (interfaceNodeRemovedHandler_)
                    interfaceNodeRemovedHandler_(iterator->id);
            }
            return false;
        }
        restored.push_back(std::move(node));
    }
    interfaceNodes_ = std::move(restored);
    setSnapshot(snapshot_);
    return true;
}

bool PatchbayCanvas::restoreLogicalConnections(std::vector<ConnectionInfo> connections)
{
    logicalConnections_.clear();
    pendingLogicalConnections_ = std::move(connections);
    logicalConnectionRestoreRetries_ = 0;
    retryPendingLogicalConnections();
    invalidateRack();
    setSnapshot(snapshot_);
    return true;
}

bool PatchbayCanvas::addInterfaceNode(const QString &type, const QPointF &position)
{
    PortKind kind = PortKind::unknown;
    Direction direction = Direction::unknown;
    QString defaultName;
    if (type == QStringLiteral("audio_in"))
    {
        kind = PortKind::audio;
        direction = Direction::output;
        defaultName = QStringLiteral("Sub Graph Audio In");
    }
    else if (type == QStringLiteral("audio_out"))
    {
        kind = PortKind::audio;
        direction = Direction::input;
        defaultName = QStringLiteral("Sub Graph Audio Out");
    }
    else if (type == QStringLiteral("midi_in"))
    {
        kind = PortKind::midi;
        direction = Direction::output;
        defaultName = QStringLiteral("Sub Graph MIDI In");
    }
    else if (type == QStringLiteral("midi_out"))
    {
        kind = PortKind::midi;
        direction = Direction::input;
        defaultName = QStringLiteral("Sub Graph MIDI Out");
    }
    else
    {
        return false;
    }

    std::size_t suffix = 1;
    for (;; ++suffix)
    {
        const auto candidateId =
            sceneContext_.id + "/interface-" + type.toStdString() + "-" + std::to_string(suffix);
        if (std::none_of(interfaceNodes_.cbegin(), interfaceNodes_.cend(),
                         [&candidateId](const auto &node) { return node.id == candidateId; }))
            break;
    }

    PatchbayInterfaceInfo node;
    node.id = sceneContext_.id + "/interface-" + type.toStdString() + "-" + std::to_string(suffix);
    node.type = type;
    node.name = defaultName + QStringLiteral(" %1").arg(static_cast<qulonglong>(suffix));
    node.kind = kind;
    node.direction = direction;
    node.position = position;
    if (node.position.isNull())
    {
        const auto sameDirectionCount = static_cast<double>(
            std::count_if(interfaceNodes_.cbegin(), interfaceNodes_.cend(),
                          [direction](const auto &value) { return value.direction == direction; }));
        node.position = {direction == Direction::output ? -360.0 : 360.0,
                         -120.0 + sameDirectionCount * 90.0};
    }
    if (interfaceNodeAddedHandler_ && !interfaceNodeAddedHandler_(node))
        return false;
    if (node.portId.empty())
        return false;

    interfaceNodes_.push_back(std::move(node));
    setSnapshot(snapshot_);
    projectDirty_ = true;
    return true;
}

bool PatchbayCanvas::saveProject(const QString &filePath) const
{
    return saveProject(filePath, {});
}

bool PatchbayCanvas::saveProject(const QString &filePath,
                                 const std::vector<PatchbayProjectModule> &modules) const
{
    return saveProject(filePath, modules, {});
}

bool PatchbayCanvas::saveProject(const QString &filePath,
                                 const std::vector<PatchbayProjectModule> &modules,
                                 const std::vector<PatchbaySubGraphProject> &subGraphs) const
{
    if (!migrationSource_.isEmpty() && QFileInfo(filePath) == QFileInfo(migrationSource_))
        return false;
    auto project = snapshot_;
    project.connections = projectConnections();
    auto layout = rackLayout_;
    for (const auto &id : pruneRemovedSplitters(project, modules))
        layout.erase("main", id);
    const auto settings = patchbaySettings();
    QJsonArray clients;
    for (const auto &client : project.clients)
    {
        clients.append(
            QJsonObject{{QStringLiteral("id"), QString::fromStdString(client.id)},
                        {QStringLiteral("name"), QString::fromStdString(client.name)},
                        {QStringLiteral("alias"), QString::fromStdString(client.alias)},
                        {QStringLiteral("icon"), QString::fromStdString(client.iconName)},
                        {QStringLiteral("uri"), QString::fromStdString(client.uri)},
                        {QStringLiteral("x"), client.x},
                        {QStringLiteral("y"), client.y},
                        {QStringLiteral("split"), client.split},
                        {QStringLiteral("alive"), client.alive}});
    }

    const auto ports = savePorts(project.ports);

    QJsonArray connections;
    for (const auto &connection : project.connections)
    {
        connections.append(QJsonObject{
            {QStringLiteral("source"), QString::fromStdString(connection.sourcePortId)},
            {QStringLiteral("destination"), QString::fromStdString(connection.destinationPortId)},
            {QStringLiteral("alive"), connection.alive}});
    }

    QJsonArray layouts;
    for (const auto &client : project.clients)
    {
        const auto addLayout = [&layouts, &settings](const QString &key, QPointF fallback) {
            const auto xKey = QStringLiteral("layout/%1/x").arg(key);
            const auto yKey = QStringLiteral("layout/%1/y").arg(key);
            layouts.append(
                QJsonObject{{QStringLiteral("key"), key},
                            {QStringLiteral("x"), settings.value(xKey, fallback.x()).toDouble()},
                            {QStringLiteral("y"), settings.value(yKey, fallback.y()).toDouble()}});
        };
        const auto clientKey = QString::fromStdString(client.id);
        addLayout(clientKey, {client.x, client.y});
        if (client.split && clientCanSplit(project, client.id))
        {
            addLayout(clientKey + QStringLiteral("/input"), {client.x, client.y});
            addLayout(clientKey + QStringLiteral("/output"),
                      {client.x + kMinimumNodeWidth + 52.0, client.y});
        }
    }


    const auto version = WinJACKNexus::Patchbay::Rack::requiresSplitters(modules) ? 3 : 2;
    auto root = QJsonObject{
        {QStringLiteral("version"), version},
                            {QStringLiteral("app"), QStringLiteral("WinJACKNexus")},
                            {QStringLiteral("clients"), clients},
                            {QStringLiteral("ports"), ports},
                            {QStringLiteral("connections"), connections},
                            {QStringLiteral("layouts"), layouts},
                            {QStringLiteral("mixers"), QJsonArray{}},
                            {QStringLiteral("switches"), QJsonArray{}}};
    if (!writeProjectNodes(root, modules, subGraphs))
        return false;
    if (!migrationReport_.isEmpty() && (version == 3 || migrationReport_.contains("skipped")))
        root.insert("rackMigration", migrationReport_);
    if (!layout.cabinets.empty())
        root.insert(QStringLiteral("rackView"), layout.save());
    const auto meterbridgeState = meterbridgeProjectStateFromService();
    root.insert(QStringLiteral("meters"),
                meterbridgeState.value(QStringLiteral("meters")).toArray());
    if (meterbridgeState.value(QStringLiteral("meterbridgeWindow")).isObject())
        root.insert(QStringLiteral("meterbridgeWindow"),
                    meterbridgeState.value(QStringLiteral("meterbridgeWindow")).toObject());

    root.insert(QStringLiteral("signalSwitchStateBase64"),
                WinJACKNexus::ControlDeck::Service::instance().state.toBase64());
    const QJsonDocument document(root);

    QSaveFile file(filePath);
    return file.open(QIODevice::WriteOnly) &&
           file.write(document.toJson(QJsonDocument::Indented)) >= 0 && file.commit();
}

bool PatchbayCanvas::loadProject(const QString &filePath)
{
    std::vector<PatchbayProjectModule> modules;
    return loadProject(filePath, modules);
}

bool PatchbayCanvas::loadProject(const QString &filePath,
                                 std::vector<PatchbayProjectModule> &modules)
{
    std::vector<PatchbaySubGraphProject> subGraphs;
    return loadProject(filePath, modules, subGraphs);
}

bool PatchbayCanvas::loadProject(const QString &filePath,
                                 std::vector<PatchbayProjectModule> &modules,
                                 std::vector<PatchbaySubGraphProject> &subGraphs)
{
    migrationError_.clear();
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly))
        return false;

    QJsonParseError error;
    const auto document = QJsonDocument::fromJson(file.readAll(), &error);
    const auto version = document.object().value(QStringLiteral("version")).toInt();
    if (error.error != QJsonParseError::NoError || !document.isObject() ||
        document.object().value("format") == "wjnrack" || version < 1 || version > 3)
    {
        return false;
    }

    Snapshot project;
    auto root = document.object();
    const auto skipped = version < 3 ? recoverLegacyIdentities(root) : QJsonArray{};
    const auto switchValue = root.value(QStringLiteral("signalSwitchStateBase64"));
    WinJACKNexus::ControlDeck::State switchState;
    if (!switchValue.isUndefined() &&
        (!switchValue.isString() ||
         !WinJACKNexus::ControlDeck::State::fromBase64(switchValue.toString(), &switchState)))
        return false;
    const QJsonObject meterState = {
        {QStringLiteral("meters"), root.value(QStringLiteral("meters")).toArray()},
        {QStringLiteral("meterbridgeWindow"),
         root.value(QStringLiteral("meterbridgeWindow")).toObject()}};
    for (const auto &value : root.value(QStringLiteral("clients")).toArray())
    {
        const auto item = value.toObject();
        ClientInfo client;
        client.id = item.value(QStringLiteral("id")).toString().toStdString();
        client.name = item.value(QStringLiteral("name")).toString().toStdString();
        if (client.id.empty() || client.name.empty())
            return false;
        client.alias = item.value(QStringLiteral("alias")).toString().toStdString();
        client.iconName = item.value(QStringLiteral("icon")).toString().toStdString();
        client.uri = item.value(QStringLiteral("uri")).toString().toStdString();
        client.x = item.value(QStringLiteral("x")).toDouble();
        client.y = item.value(QStringLiteral("y")).toDouble();
        client.split = item.value(QStringLiteral("split")).toBool();
        client.alive = item.value(QStringLiteral("alive")).toBool(true);
        project.clients.push_back(std::move(client));
    }

    if (!readPorts(root.value(QStringLiteral("ports")).toArray(), project.ports))
        return false;

    for (const auto &value : root.value(QStringLiteral("connections")).toArray())
    {
        const auto item = value.toObject();
        ConnectionInfo connection;
        connection.sourcePortId = item.value(QStringLiteral("source")).toString().toStdString();
        connection.destinationPortId =
            item.value(QStringLiteral("destination")).toString().toStdString();
        if (connection.sourcePortId.empty() || connection.destinationPortId.empty())
            return false;
        connection.alive = item.value(QStringLiteral("alive")).toBool(true);
        project.connections.push_back(std::move(connection));
    }

    std::vector<PatchbayProjectModule> loadedModules;
    std::vector<PatchbaySubGraphProject> loadedSubGraphs;
    if (!readProjectNodes(root, loadedModules, loadedSubGraphs))
        return false;

    for (const auto &layout : root.value("layouts").toArray())
        if (layout.toObject().value("key").toString().isEmpty())
            return false;
    const auto removed = pruneRemovedSplitters(project, loadedModules);
    QJsonObject conversion;
    if (!WinJACKNexus::Patchbay::Rack::prepareProject(version, project, loadedModules, loadedSubGraphs,
                                                      conversion, migrationError_))
        return false;
    if (!skipped.isEmpty())
    {
        conversion.insert("schema", 1);
        conversion.insert("sourceVersion", version);
        conversion.insert("skipped", skipped);
    }
    // Publish only after validation, including disconnected branches and every
    // virtual graph, so a rejected project cannot change the current session.
    migrationSource_ = conversion.isEmpty() ? QString{} : QFileInfo(filePath).absoluteFilePath();
    migrationReport_ = conversion.isEmpty() ? root.value("rackMigration").toObject() : conversion;
    meterbridgeProjectState_ = meterState;
    auto settings = patchbaySettings();
    for (const auto &client : project.clients)
    {
        const auto key = QString::fromStdString(client.id);
        settings.setValue(QStringLiteral("layout/%1/x").arg(key), client.x);
        settings.setValue(QStringLiteral("layout/%1/y").arg(key), client.y);
        settings.setValue(QStringLiteral("layout/%1/split").arg(key), client.split);
    }
    for (const auto &value : root.value(QStringLiteral("layouts")).toArray())
    {
        const auto item = value.toObject();
        const auto key = item.value(QStringLiteral("key")).toString();
        if (removed.contains(key.section('/', 0, 0).toStdString()))
            continue;
        settings.setValue(QStringLiteral("layout/%1/x").arg(key),
                          item.value(QStringLiteral("x")).toDouble());
        settings.setValue(QStringLiteral("layout/%1/y").arg(key),
                          item.value(QStringLiteral("y")).toDouble());
    }
    rackLayout_ = WinJACKNexus::Patchbay::Rack::Layout::read(root.value("rackView").toObject());
    for (const auto &id : removed)
        rackLayout_.erase("main", id);
    ++rackGeneration_;
    savedJackConnections_ = project.connections;
    jackConnectionRestoreRetries_ = 0;
    setSnapshot(project);
    modules = std::move(loadedModules);
    subGraphs = std::move(loadedSubGraphs);
    controlDeckProjectState_ = switchValue.toString();
    projectDirty_ = !removed.empty() || !migrationSource_.isEmpty();
    return true;
}

bool PatchbayCanvas::restoreJackConnections(WinJACKNexus::Audio::JackClient &client)
{
    if (!client.isOpen())
        return false;

    auto &api = WinJACKNexus::Audio::JackApi::instance();
    const auto currentPortId = [this](const std::string &savedPortId) -> const std::string * {
        const auto saved =
            std::find_if(snapshot_.ports.cbegin(), snapshot_.ports.cend(),
                         [&savedPortId](const auto &port) { return port.id == savedPortId; });
        if (saved == snapshot_.ports.cend())
            return nullptr;

        const auto current = std::find_if(
            snapshot_.ports.cbegin(), snapshot_.ports.cend(), [&saved](const auto &port) {
                return port.alive && port.clientId == saved->clientId && port.kind == saved->kind &&
                       port.direction == saved->direction && port.ordinal == saved->ordinal;
            });
        return current == snapshot_.ports.cend() ? nullptr : &current->id;
    };
    bool restored = false;
    bool pending = false;
    std::vector<ConnectionInfo> remaining;
    for (const auto &connection : savedJackConnections_)
    {
        if (!connection.alive)
        {
            remaining.push_back(connection);
            continue;
        }

        const auto *sourceId = currentPortId(connection.sourcePortId);
        const auto *destinationId = currentPortId(connection.destinationPortId);
        const auto &resolvedSourceId = sourceId == nullptr ? connection.sourcePortId : *sourceId;
        const auto &resolvedDestinationId =
            destinationId == nullptr ? connection.destinationPortId : *destinationId;
        const auto *source = api.portByName(client.nativeHandle(), resolvedSourceId.c_str());
        const auto *destination =
            api.portByName(client.nativeHandle(), resolvedDestinationId.c_str());
        const auto sourceInfo = std::find_if(
            snapshot_.ports.cbegin(), snapshot_.ports.cend(),
            [&sourceId](const auto &port) { return sourceId != nullptr && port.id == *sourceId; });
        const auto destinationInfo = std::find_if(
            snapshot_.ports.cbegin(), snapshot_.ports.cend(), [&destinationId](const auto &port) {
                return destinationId != nullptr && port.id == *destinationId;
            });
        if (!source || !destination || resolvedSourceId == resolvedDestinationId ||
            (sourceInfo != snapshot_.ports.cend() && destinationInfo != snapshot_.ports.cend() &&
             sourceInfo->clientId == destinationInfo->clientId))
        {
            pending = true;
            remaining.push_back(connection);
            continue;
        }
        // Retire an imported route once it is confirmed. A later disconnect
        // from an external JACK client must not replay a stale saved edge.
        bool present = false;
        bool occupied = false;
        for (const auto *port : {source, destination})
        {
            if (const auto **names = api.portGetConnections(port))
            {
                for (const auto **name = names; *name; ++name)
                {
                    occupied = true;
                    if (port == source && resolvedDestinationId == *name)
                        present = true;
                }
                api.freeMemory(names);
            }
        }
        if (present || (!occupied && api.connect(client.nativeHandle(), resolvedSourceId.c_str(),
                                                 resolvedDestinationId.c_str()) == 0))
        {
            restored = true;
            if (std::none_of(snapshot_.connections.begin(), snapshot_.connections.end(),
                             [&](const auto &edge) {
                                 return edge.sourcePortId == resolvedSourceId &&
                                        edge.destinationPortId == resolvedDestinationId;
                             }))
                snapshot_.connections.push_back({resolvedSourceId, resolvedDestinationId});
        }
        else
        {
            pending = true;
            remaining.push_back(connection);
        }
    }
    savedJackConnections_ = std::move(remaining);
    if (restored)
    {
        invalidateRack();
        scheduleSnapshotRefresh();
    }
    if (pending && ++jackConnectionRestoreRetries_ < 5)
    {
        QTimer::singleShot(100, this, [this, &client, generation = rackGeneration_] {
            if (generation == rackGeneration_)
                restoreJackConnections(client);
        });
    }
    else if (!pending)
    {
        jackConnectionRestoreRetries_ = 0;
    }
    return restored;
}

void PatchbayCanvas::setSnapshot(const Snapshot &snapshot)
{
    const QSignalBlocker sceneSignals(scene());
    std::unordered_set<std::string> selectedClientIds;
    for (const auto *item : scene()->selectedItems())
    {
        if (item->data(0).isValid())
            selectedClientIds.insert(item->data(0).toString().toStdString());
    }
    if (!selectedNodeId_.empty())
        selectedClientIds.insert(selectedNodeId_);

    Snapshot restored = snapshot;
    std::unordered_set<std::string> generatedClientIds;
    for (const auto &subGraph : subGraphNodes_)
        generatedClientIds.insert(subGraph.id);
    if (sceneContext_.isSubGraph)
    {
        for (const auto &interfaceNode : interfaceNodes_)
        {
            generatedClientIds.insert(interfaceNode.id);
            if (!interfaceNode.portId.empty())
                generatedClientIds.insert(std::string(jackClientName(interfaceNode.portId)));
            if (!interfaceNode.externalPortId.empty())
                generatedClientIds.insert(
                    std::string(jackClientName(interfaceNode.externalPortId)));
        }
    }
    for (const auto &subGraph : subGraphNodes_)
    {
        for (const auto &interfaceNode : subGraph.interfaces)
        {
            if (!interfaceNode.portId.empty())
                generatedClientIds.insert(std::string(jackClientName(interfaceNode.portId)));
            if (!interfaceNode.externalPortId.empty())
                generatedClientIds.insert(
                    std::string(jackClientName(interfaceNode.externalPortId)));
        }
    }
    generatedClientIds.insert("WinJACKNexus-Patchbay");
    std::unordered_map<std::string, std::string> logicalPortOwners;
    const auto collectLogicalPorts =
        [&logicalPortOwners](const std::vector<PatchbayInterfaceInfo> &interfaces,
                             const std::string &ownerId) {
            for (const auto &interfaceNode : interfaces)
            {
                if (!interfaceNode.portId.empty())
                    logicalPortOwners[interfaceNode.portId] = ownerId;
            }
        };
    if (sceneContext_.isSubGraph)
        collectLogicalPorts(interfaceNodes_, sceneContext_.id);
    for (const auto &subGraph : subGraphNodes_)
        collectLogicalPorts(subGraph.interfaces, subGraph.id);
    const auto isSubGraphConnection = [&logicalPortOwners](const ConnectionInfo &connection) {
        const auto sourceOwner = logicalPortOwners.find(connection.sourcePortId);
        const auto destinationOwner = logicalPortOwners.find(connection.destinationPortId);
        return sourceOwner != logicalPortOwners.cend() &&
               destinationOwner != logicalPortOwners.cend() &&
               sourceOwner->second == destinationOwner->second;
    };
    if (!sceneContext_.isSubGraph && connectionDisconnectHandler_)
    {
        for (const auto &connection : snapshot.connections)
        {
            if (!connection.alive || !isSubGraphConnection(connection))
                continue;
            const auto sourceClient = jackClientName(connection.sourcePortId);
            const auto destinationClient = jackClientName(connection.destinationPortId);
            if (!sourceClient.empty() && sourceClient == destinationClient)
                connectionDisconnectHandler_(connection.sourcePortId, connection.destinationPortId);
        }
    }
    std::erase_if(restored.clients, [&generatedClientIds](const auto &client) {
        return generatedClientIds.contains(client.id);
    });
    std::erase_if(restored.ports, [&generatedClientIds](const auto &port) {
        return generatedClientIds.contains(port.clientId);
    });

    const auto portLabel = [](const PatchbayInterfaceInfo &port) {
        return WinJACKNexus::Patchbay::Rack::interfaceLabel(port.type, port.name).toStdString();
    };
    const auto addInterfaceClient = [&restored,
                                     &portLabel](const PatchbayInterfaceInfo &interfaceNode) {
        if (interfaceNode.id.empty() || interfaceNode.portId.empty())
            return;
        ClientInfo client;
        client.id = interfaceNode.id;
        client.name = interfaceNode.name.toStdString();
        client.alias = portLabel(interfaceNode);
        client.x = interfaceNode.position.x();
        client.y = interfaceNode.position.y();
        restored.clients.push_back(std::move(client));
        restored.ports.push_back({.id = interfaceNode.portId,
                                  .clientId = interfaceNode.id,
                                  .name = interfaceNode.name.toStdString(),
                                  .alias = portLabel(interfaceNode),
                                  .kind = interfaceNode.kind,
                                  .direction = interfaceNode.direction,
                                  .groupHints = interfaceNode.direction == Direction::input
                                                    ? PortGroupHint::mainInput
                                                    : PortGroupHint::mainOutput,
                                  .ordinal = 0,
                                  .alive = true});
    };
    const auto addSubGraphClient = [&restored, &portLabel](const PatchbaySubGraphInfo &subGraph) {
        ClientInfo client;
        client.id = subGraph.id;
        client.name = subGraph.name.toStdString();
        client.alias = client.name;
        client.x = subGraph.position.x();
        client.y = subGraph.position.y();
        restored.clients.push_back(std::move(client));
        for (std::size_t index = 0; index < subGraph.interfaces.size(); ++index)
        {
            const auto &interfaceNode = subGraph.interfaces[index];
            const auto &externalPortId = interfaceNode.externalPortId.empty()
                                             ? interfaceNode.portId
                                             : interfaceNode.externalPortId;
            if (interfaceNode.id.empty() || externalPortId.empty())
                continue;
            const auto externalDirection =
                interfaceNode.direction == Direction::input ? Direction::output : Direction::input;
            restored.ports.push_back({.id = externalPortId,
                                      .clientId = subGraph.id,
                                      .name = interfaceNode.name.toStdString(),
                                      .alias = portLabel(interfaceNode),
                                      .kind = interfaceNode.kind,
                                      .direction = externalDirection,
                                      .groupHints = externalDirection == Direction::input
                                                        ? PortGroupHint::mainInput
                                                        : PortGroupHint::mainOutput,
                                      .ordinal = static_cast<std::uint32_t>(index),
                                      .alive = true});
        }
    };

    if (sceneContext_.isSubGraph)
    {
        std::vector<ClientInfo> moduleClients;
        std::vector<PortInfo> modulePorts;
        for (const auto &client : snapshot.clients)
        {
            if (visibleModuleClientIds_.contains(client.id))
                moduleClients.push_back(client);
        }
        for (const auto &port : snapshot.ports)
        {
            if (visibleModuleClientIds_.contains(port.clientId))
                modulePorts.push_back(port);
        }
        restored.clients.clear();
        restored.ports.clear();
        restored.clients.insert(restored.clients.end(), moduleClients.begin(), moduleClients.end());
        restored.ports.insert(restored.ports.end(), modulePorts.begin(), modulePorts.end());
        for (const auto &interfaceNode : interfaceNodes_)
            addInterfaceClient(interfaceNode);
        for (const auto &subGraph : subGraphNodes_)
            addSubGraphClient(subGraph);
    }
    else
    {
        for (const auto &subGraph : subGraphNodes_)
            addSubGraphClient(subGraph);
        std::erase_if(restored.clients, [this](const auto &client) {
            return hiddenModuleClientIds_.contains(client.id);
        });
        std::erase_if(restored.ports, [this](const auto &port) {
            return hiddenModuleClientIds_.contains(port.clientId);
        });
    }

    const std::unordered_set<std::string> visiblePortIds = [&restored] {
        std::unordered_set<std::string> ids;
        for (const auto &port : restored.ports)
            ids.insert(port.id);
        return ids;
    }();
    if (sceneContext_.isSubGraph)
    {
        restored.connections.clear();
        for (const auto &connection : savedLogicalConnections())
        {
            if (visiblePortIds.contains(connection.sourcePortId) &&
                visiblePortIds.contains(connection.destinationPortId))
                restored.connections.push_back(connection);
        }
    }
    else
    {
        std::erase_if(restored.connections,
                      [&visiblePortIds, &isSubGraphConnection](const auto &connection) {
                          return !visiblePortIds.contains(connection.sourcePortId) ||
                                 !visiblePortIds.contains(connection.destinationPortId) ||
                                 isSubGraphConnection(connection);
                      });
    }
    auto settings = patchbaySettings();
    for (auto &client : restored.clients)
    {
        if (generatedClientIds.contains(client.id))
            continue;
        if (client.id == "system")
            client.alive = true;
        const auto key = QString::fromStdString(client.id);
        if (settings.contains(QStringLiteral("layout/%1/x").arg(key)))
        {
            client.x = settings.value(QStringLiteral("layout/%1/x").arg(key)).toDouble();
            client.y = settings.value(QStringLiteral("layout/%1/y").arg(key)).toDouble();
        }
        if (settings.contains(QStringLiteral("layout/%1/split").arg(key)))
            client.split = settings.value(QStringLiteral("layout/%1/split").arg(key)).toBool();
        else if (client.id == "system")
            client.split = true;
    }
    for (auto &client : restored.clients)
    {
        if (client.split && !clientCanSplit(restored, client.id))
            client.split = false;
    }
    if (hasSameRenderableGraph(renderedSnapshot_, restored))
    {
        if (!hasSameRenderableGraph(snapshot_, restored))
        {
            snapshot_ = std::move(restored);
            invalidateRack();
        }
        return;
    }

    cancelDragState();
    snapshot_ = std::move(restored);
    invalidateRack();
    renderedSnapshot_ = snapshot_;
    scene()->clear();

    std::unordered_map<std::string, std::vector<PortInfo>> portsByClient;
    std::unordered_set<std::string> offlineClients;
    for (const auto &client : snapshot_.clients)
        if (!client.alive)
            offlineClients.insert(client.id);
    for (const auto &port : snapshot_.ports)
        if (port.alive || offlineClients.contains(port.clientId))
            portsByClient[port.clientId].push_back(port);

    std::unordered_map<std::string, CanvasNode *> nodesByPort;
    for (const auto &client : snapshot_.clients)
    {
        if (generatedClientIds.contains(client.id))
            continue;

        const auto addNode = [this, &client, &portsByClient, &nodesByPort, &selectedClientIds](
                                 std::vector<PortInfo> ports, QPointF position,
                                 Direction portDirection, const QString &layoutKey, const char *key,
                                 const char *english, const QVariantMap &arguments) {
            const auto label = canvasText(key, english, arguments);
            ClientInfo displayClient = client;
            displayClient.alias = label.toStdString();
            auto *node = new CanvasNode(
                std::move(displayClient), std::move(ports),
                [this](const std::string &portId, const QPointF &position) {
                    beginPortDrag(portId, position);
                },
                [this](const QPointF &position) { updatePortDrag(position); },
                [this](const QPointF &position) { finishPortDrag(position); });
            node->setPos(position);
            node->setData(0, QString::fromStdString(client.id));
            node->setData(3, layoutKey);
            node->setData(4, position);
            node->setData(5, QVariantMap{{"key", QByteArray(key)},
                                         {"english", QByteArray(english)},
                                         {"arguments", arguments}});
            node->setDisplayTitle(label);
            node->setSelected(selectedClientIds.contains(client.id));
            scene()->addItem(node);
            for (const auto &port : portsByClient[client.id])
            {
                if (port.direction == portDirection)
                    nodesByPort.emplace(port.id, node);
            }
        };

        if (!client.split)
        {
            auto ports = portsByClient[client.id];
            auto *node = new CanvasNode(
                client, std::move(ports),
                [this](const std::string &portId, const QPointF &position) {
                    beginPortDrag(portId, position);
                },
                [this](const QPointF &position) { updatePortDrag(position); },
                [this](const QPointF &position) { finishPortDrag(position); });
            node->setPos(client.x, client.y);
            node->setData(0, QString::fromStdString(client.id));
            node->setData(3, QString::fromStdString(client.id));
            node->setData(4, QPointF(client.x, client.y));
            node->setSelected(selectedClientIds.contains(client.id));
            scene()->addItem(node);
            for (const auto &port : portsByClient[client.id])
                nodesByPort.emplace(port.id, node);
            continue;
        }

        std::vector<PortInfo> inputs;
        std::vector<PortInfo> outputs;
        for (const auto &port : portsByClient[client.id])
        {
            if (port.direction == Direction::input)
                inputs.push_back(port);
            else
                outputs.push_back(port);
        }
        const auto inputLayoutKey = QString::fromStdString(client.id) + QStringLiteral("/input");
        const auto outputLayoutKey = QString::fromStdString(client.id) + QStringLiteral("/output");
        const auto positionFor = [&settings](const QString &layoutKey, QPointF fallback) {
            const auto xKey = QStringLiteral("layout/%1/x").arg(layoutKey);
            const auto yKey = QStringLiteral("layout/%1/y").arg(layoutKey);
            return settings.contains(xKey)
                       ? QPointF(settings.value(xKey).toDouble(), settings.value(yKey).toDouble())
                       : fallback;
        };
        const bool isSystem = client.id == "system";
        const QVariantMap labelArguments{
            {QStringLiteral("name"),
             QString::fromStdString(client.alias.empty() ? client.name : client.alias)}};
        addNode(std::move(inputs), positionFor(inputLayoutKey, {client.x, client.y}),
                Direction::input, inputLayoutKey,
                isSystem ? "canvas.systemPlayback" : "canvas.inputGroup",
                isSystem ? "system playback" : "{name} · Inputs", labelArguments);
        const auto inputWidth = CanvasNode::preferredWidth(client, inputs);
        addNode(std::move(outputs),
                positionFor(outputLayoutKey, {client.x + inputWidth + 52.0, client.y}),
                Direction::output, outputLayoutKey,
                isSystem ? "canvas.systemCapture" : "canvas.outputGroup",
                isSystem ? "system capture" : "{name} · Outputs", labelArguments);
    }

    for (const auto &interfaceNode : interfaceNodes_)
    {
        const auto client = std::find_if(
            snapshot_.clients.cbegin(), snapshot_.clients.cend(),
            [&interfaceNode](const auto &value) { return value.id == interfaceNode.id; });
        if (client == snapshot_.clients.cend())
            continue;
        auto ports = portsByClient[interfaceNode.id];
        auto *node = new CanvasNode(
            *client, std::move(ports),
            [this](const std::string &portId, const QPointF &position) {
                beginPortDrag(portId, position);
            },
            [this](const QPointF &position) { updatePortDrag(position); },
            [this](const QPointF &position) { finishPortDrag(position); });
        node->setPos(client->x, client->y);
        node->setData(0, QString::fromStdString(interfaceNode.id));
        node->setData(3, QString::fromStdString(interfaceNode.id));
        node->setData(4, QPointF(client->x, client->y));
        node->setSelected(selectedClientIds.contains(interfaceNode.id));
        scene()->addItem(node);
        for (const auto &port : portsByClient[interfaceNode.id])
            nodesByPort.emplace(port.id, node);
    }

    for (const auto &subGraph : subGraphNodes_)
    {
        const auto client =
            std::find_if(snapshot_.clients.cbegin(), snapshot_.clients.cend(),
                         [&subGraph](const auto &value) { return value.id == subGraph.id; });
        if (client == snapshot_.clients.cend())
            continue;
        auto *node = new CanvasNode(
            *client, portsByClient[subGraph.id],
            [this](const std::string &portId, const QPointF &position) {
                beginPortDrag(portId, position);
            },
            [this](const QPointF &position) { updatePortDrag(position); },
            [this](const QPointF &position) { finishPortDrag(position); },
            [this, id = subGraph.id] {
                if (rackOpenHandler_)
                    rackOpenHandler_(id);
                else if (subGraphNodeDoubleClickHandler_)
                    subGraphNodeDoubleClickHandler_(id);
            });
        node->setPos(client->x, client->y);
        node->setData(0, QString::fromStdString(subGraph.id));
        node->setData(3, QString::fromStdString(subGraph.id));
        node->setData(4, QPointF(client->x, client->y));
        node->setSelected(selectedClientIds.contains(subGraph.id));
        scene()->addItem(node);
        for (const auto &port : portsByClient[subGraph.id])
            nodesByPort.emplace(port.id, node);
    }

    for (auto *item : scene()->items())
    {
        if (auto *node = dynamic_cast<CanvasNode *>(item))
        {
            const auto found = clientThemeScopes_.find(node->data(0).toString().toStdString());
            node->setThemeScope(found == clientThemeScopes_.end() ? QString() : found->second);
            const auto overrideColor =
                clientColorOverrides_.find(node->data(0).toString().toStdString());
            node->setInstanceColor(
                overrideColor == clientColorOverrides_.end() ? QColor() : overrideColor->second);
        }
    }

    std::unordered_map<std::string, const PortInfo *> ports;
    for (const auto &port : snapshot_.ports)
        ports.emplace(port.id, &port);

    for (const auto &connection : snapshot_.connections)
    {
        const auto sourcePort = ports.find(connection.sourcePortId);
        const auto destinationPort = ports.find(connection.destinationPortId);
        if (sourcePort == ports.end() || destinationPort == ports.end())
            continue;
        const auto sourceNode = nodesByPort.find(connection.sourcePortId);
        const auto destinationNode = nodesByPort.find(connection.destinationPortId);
        if (sourceNode == nodesByPort.end() || destinationNode == nodesByPort.end())
            continue;

        const QColor color = wireColor(sourcePort->second->kind);
        auto *line = new CanvasConnection(
            connection.sourcePortId, connection.destinationPortId, sourcePort->second->kind,
            [this](const std::string &source, const std::string &destination,
                   const QPointF &position) { beginConnectionDrag(source, destination, position); },
            [this](const QPointF &position) { updateConnectionDrag(position); },
            [this](const QPointF &position) { finishConnectionDrag(position); });
        line->setPath(
            connectionPath(sourceNode->second->portPosition(connection.sourcePortId),
                           destinationNode->second->portPosition(connection.destinationPortId)));
        const bool offline = !connection.alive || !sourcePort->second->alive || !destinationPort->second->alive;
        line->setPen(QPen(color, 2.5, offline ? Qt::DashLine : Qt::SolidLine, Qt::RoundCap));
        line->setZValue(-1.0);
        line->setFlag(QGraphicsItem::ItemIsSelectable);
        line->setData(1, QString::fromStdString(connection.sourcePortId));
        line->setData(2, QString::fromStdString(connection.destinationPortId));
        scene()->addItem(line);
    }

    applySearchFilter();
    if (!selectedNodeId_.empty())
        selectNode(selectedNodeId_);
    const auto componentOpacity =
        WinJACKNexus::UI::ThemeBackground::componentOpacity(QStringLiteral("patchbay"));
    for (auto *item : scene()->items())
        if (!item->parentItem())
            item->setOpacity(componentOpacity);
    notifySelection();
}

void PatchbayCanvas::setVisibleModuleClientIds(std::unordered_set<std::string> clientIds)
{
    visibleModuleClientIds_ = std::move(clientIds);
}

void PatchbayCanvas::setHiddenModuleClientIds(std::unordered_set<std::string> clientIds)
{
    hiddenModuleClientIds_ = std::move(clientIds);
}

void PatchbayCanvas::setClientThemeScopes(std::unordered_map<std::string, QString> scopes)
{
    clientThemeScopes_ = std::move(scopes);
    for (auto *item : scene()->items())
    {
        if (auto *node = dynamic_cast<CanvasNode *>(item))
        {
            const auto found = clientThemeScopes_.find(node->data(0).toString().toStdString());
            node->setThemeScope(found == clientThemeScopes_.end() ? QString() : found->second);
            node->update();
        }
    }
}

void PatchbayCanvas::setClientColorOverride(const std::string &clientId, const QColor &color)
{
    if (color.isValid())
        clientColorOverrides_[clientId] = color;
    else
        clientColorOverrides_.erase(clientId);
    for (auto *item : scene()->items())
        if (auto *node = dynamic_cast<CanvasNode *>(item);
            node != nullptr && node->data(0).toString().toStdString() == clientId)
            node->setInstanceColor(color);
}

bool PatchbayCanvas::isProjectDirty() const noexcept
{
    return projectDirty_;
}

void PatchbayCanvas::markProjectDirty() noexcept
{
    projectDirty_ = true;
}

void PatchbayCanvas::markProjectSaved() noexcept
{
    projectDirty_ = false;
}

void PatchbayCanvas::newProject()
{
    for (const auto &connection : snapshot_.connections)
    {
        if (connection.alive)
            disconnectPortPair(connection.sourcePortId, connection.destinationPortId);
    }
    snapshot_.connections.clear();
    subGraphNodes_.clear();
    interfaceNodes_.clear();
    logicalConnections_.clear();
    pendingLogicalConnections_.clear();
    savedJackConnections_.clear();
    jackConnectionRestoreRetries_ = 0;
    pendingPortId_.clear();
    rackLayout_ = {};
    migrationSource_.clear();
    migrationReport_ = {};
    migrationError_.clear();
    ++rackGeneration_;
    meterbridgeProjectState_ = {};
    controlDeckProjectState_.clear();
    setSnapshot(snapshot_);
    projectDirty_ = false;
}

void PatchbayCanvas::setClientAlias(const std::string &clientId, const QString &alias)
{
    const auto client =
        std::find_if(snapshot_.clients.begin(), snapshot_.clients.end(),
                     [&clientId](const ClientInfo &value) { return value.id == clientId; });
    if (client == snapshot_.clients.end())
        return;
    const auto newAlias = alias.trimmed().toStdString();
    if (client->alias == newAlias)
        return;
    client->alias = newAlias;
    auto &switchService = WinJACKNexus::ControlDeck::Service::instance();
    for (auto &endpoint : switchService.endpoints)
    {
        if (endpoint.context.toStdString() == sceneContext_.id && endpoint.graphClient.toStdString() == clientId)
        {
            endpoint.name = alias.trimmed().isEmpty() ? QString::fromStdString(client->name) : alias.trimmed();
            endpoint.userNamed = !alias.trimmed().isEmpty();
        }
    }
    switchService.notify();
    setSnapshot(snapshot_);
    projectDirty_ = true;
}

void PatchbayCanvas::setClientSplit(const std::string &clientId, bool split)
{
    const auto client =
        std::find_if(snapshot_.clients.begin(), snapshot_.clients.end(),
                     [&clientId](const ClientInfo &value) { return value.id == clientId; });
    if (client == snapshot_.clients.end() || isSubGraphNode(clientId) || client->split == split)
        return;
    if (split && !clientCanSplit(snapshot_, clientId))
        return;
    client->split = split;
    auto settings = patchbaySettings();
    settings.setValue(QStringLiteral("layout/%1/split").arg(QString::fromStdString(clientId)),
                      split);
    setSnapshot(snapshot_);
    projectDirty_ = true;
}

std::string PatchbayCanvas::selectedNodeId() const
{
    if (!selectedNodeId_.empty())
        return selectedNodeId_;
    for (const auto *item : scene()->selectedItems())
    {
        if (item->data(0).isValid())
            return item->data(0).toString().toStdString();
    }
    return {};
}

void PatchbayCanvas::selectNode(const std::string &clientId)
{
    if (clientId.empty())
        return;
    for (auto *item : scene()->selectedItems())
        item->setSelected(false);
    for (auto *item : scene()->items())
    {
        if (item->data(0).toString().toStdString() == clientId)
        {
            item->setSelected(true);
            selectedNodeId_ = clientId;
            return;
        }
    }
}

void PatchbayCanvas::setNodeSelectionHandler(std::function<void(const std::string &)> handler)
{
    nodeSelectionHandler_ = std::move(handler);
    notifySelection();
}

void PatchbayCanvas::setConnectionConnectHandler(
    std::function<bool(const std::string &, const std::string &)> handler)
{
    connectionConnectHandler_ = std::move(handler);
}

void PatchbayCanvas::setConnectionDisconnectHandler(
    std::function<bool(const std::string &, const std::string &)> handler)
{
    connectionDisconnectHandler_ = std::move(handler);
}

void PatchbayCanvas::setSubGraphNodeDoubleClickHandler(
    std::function<void(const std::string &)> handler)
{
    subGraphNodeDoubleClickHandler_ = std::move(handler);
}

void PatchbayCanvas::setSubGraphNodeRenamedHandler(
    std::function<void(const std::string &, const QString &)> handler)
{
    subGraphNodeRenamedHandler_ = std::move(handler);
}

void PatchbayCanvas::setSubGraphNodeAddedHandler(
    std::function<void(const std::string &, const QString &)> handler)
{
    subGraphNodeAddedHandler_ = std::move(handler);
}

void PatchbayCanvas::setSubGraphNodeRemovedHandler(std::function<bool(const std::string &)> handler)
{
    subGraphNodeRemovedHandler_ = std::move(handler);
}

void PatchbayCanvas::setInterfaceNodeRenamedHandler(
    std::function<void(const std::string &, const QString &)> handler)
{
    interfaceNodeRenamedHandler_ = std::move(handler);
}

void PatchbayCanvas::setInterfaceNodeAddedHandler(
    std::function<bool(PatchbayInterfaceInfo &)> handler)
{
    interfaceNodeAddedHandler_ = std::move(handler);
}

void PatchbayCanvas::setInterfaceNodeRemovedHandler(
    std::function<bool(const std::string &)> handler)
{
    interfaceNodeRemovedHandler_ = std::move(handler);
}

void PatchbayCanvas::setInterfaceNodeDropHandler(
    std::function<bool(const QString &, const QPointF &)> handler)
{
    interfaceNodeDropHandler_ = std::move(handler);
    setAcceptDrops(moduleNodeDropHandler_ != nullptr || subGraphNodeDropHandler_ != nullptr ||
                   interfaceNodeDropHandler_ != nullptr);
}

void PatchbayCanvas::setSubGraphNodeDropHandler(
    std::function<bool(const QString &, const QPointF &)> handler)
{
    subGraphNodeDropHandler_ = std::move(handler);
    setAcceptDrops(moduleNodeDropHandler_ != nullptr || subGraphNodeDropHandler_ != nullptr ||
                   interfaceNodeDropHandler_ != nullptr);
}

void PatchbayCanvas::setModuleNodeHandlers(
    std::function<bool(const std::string &)> isModuleNode,
    std::function<bool(const std::string &)> copyModuleNode,
    std::function<bool(const std::string &)> removeModuleNode,
    std::function<bool(const std::string &, QWidget *)> showModuleNodeGui,
    std::function<bool(const std::string &)> canShowModuleNodeGui,
    std::function<bool(const QPointF &)> pasteModuleNode)
{
    isModuleNode_ = std::move(isModuleNode);
    copyModuleNode_ = std::move(copyModuleNode);
    removeModuleNode_ = std::move(removeModuleNode);
    showModuleNodeGui_ = std::move(showModuleNodeGui);
    canShowModuleNodeGui_ = std::move(canShowModuleNodeGui);
    pasteModuleNode_ = std::move(pasteModuleNode);
}

void PatchbayCanvas::populateDeviceMenu(QMenu &menu) const
{
    if (nodeAddMenuHandler_ && sceneContext_.isSubGraph)
        nodeAddMenuHandler_(menu, scene()->itemsBoundingRect().bottomLeft() + QPointF(0, 48));
}

void PatchbayCanvas::setNodeAddMenuHandler(std::function<void(QMenu &, const QPointF &)> handler)
{
    nodeAddMenuHandler_ = std::move(handler);
}

void PatchbayCanvas::setModuleNodeDropHandler(
    std::function<bool(const QString &, std::uint32_t, const QPointF &)> handler)
{
    moduleNodeDropHandler_ = std::move(handler);
    setAcceptDrops(moduleNodeDropHandler_ != nullptr || vstNodeDropHandler_ != nullptr ||
                   subGraphNodeDropHandler_ != nullptr || interfaceNodeDropHandler_ != nullptr);
}

void PatchbayCanvas::setBoxSelectionExclusionHandler(
    std::function<bool(const std::string &)> handler)
{
    excludeBoxSelection_ = std::move(handler);
}

void PatchbayCanvas::setBatchModuleNodeHandlers(
    std::function<std::optional<PatchbayModuleCopyInfo>(const std::string &)> inspect,
    std::function<bool(const PatchbayModuleCopyInfo &, const QPointF &)> create)
{
    inspectModuleNode_ = std::move(inspect);
    createCopiedModuleNode_ = std::move(create);
}

bool PatchbayCanvas::copySelectedNodes()
{
    std::vector<CopiedNode> copied;
    QPointF topLeft;
    bool first = true;
    std::unordered_set<std::string> seen;
    for (const auto *item : scene()->selectedItems())
    {
        if (!item->data(0).isValid())
            continue;
        const auto id = item->data(0).toString().toStdString();
        if (!seen.insert(id).second || (excludeBoxSelection_ && excludeBoxSelection_(id)))
            continue;
        CopiedNode entry;
        if (isSubGraphNode(id))
        {
            entry.kind = CopiedNode::Kind::subGraph;
            entry.detail = subGraphName(id);
        }
        else if (const auto interfaceNode =
                     std::find_if(interfaceNodes_.cbegin(), interfaceNodes_.cend(),
                                  [&id](const auto &value) { return value.id == id; });
                 interfaceNode != interfaceNodes_.cend())
        {
            entry.kind = CopiedNode::Kind::interfaceNode;
            entry.detail = interfaceNode->type;
        }
        else if (inspectModuleNode_)
        {
            const auto module = inspectModuleNode_(id);
            if (!module)
                continue;
            entry.module = *module;
        }
        else
            continue;
        entry.offset = item->scenePos();
        if (first)
        {
            topLeft = entry.offset;
            first = false;
        }
        else
        {
            topLeft.setX(qMin(topLeft.x(), entry.offset.x()));
            topLeft.setY(qMin(topLeft.y(), entry.offset.y()));
        }
        copied.push_back(std::move(entry));
    }
    if (copied.empty())
        return false;
    for (auto &entry : copied)
        entry.offset -= topLeft;
    copiedNodes_ = std::move(copied);
    copiedSubGraphName_.clear();
    copiedInterfaceType_.clear();
    return true;
}

bool PatchbayCanvas::pasteCopiedNodes(const QPointF &position)
{
    if (copiedNodes_.empty())
    {
        if (!copiedSubGraphName_.isEmpty())
            return !addSubGraph(copiedSubGraphName_, position).empty();
        if (!copiedInterfaceType_.isEmpty())
            return addInterfaceNode(copiedInterfaceType_, position);
        return pasteModuleNode_ && pasteModuleNode_(position);
    }
    bool added = false;
    for (const auto &entry : copiedNodes_)
    {
        const auto target = position + entry.offset;
        switch (entry.kind)
        {
        case CopiedNode::Kind::module:
            added =
                (createCopiedModuleNode_ && createCopiedModuleNode_(entry.module, target)) || added;
            break;
        case CopiedNode::Kind::subGraph:
            added = !addSubGraph(entry.detail, target).empty() || added;
            break;
        case CopiedNode::Kind::interfaceNode:
            added = addInterfaceNode(entry.detail, target) || added;
            break;
        }
    }
    return added;
}

bool PatchbayCanvas::removeSelectedNodes()
{
    std::vector<std::string> ids;
    std::unordered_set<std::string> seen;
    for (const auto *item : scene()->selectedItems())
    {
        if (!item->data(0).isValid())
            continue;
        const auto id = item->data(0).toString().toStdString();
        if (seen.insert(id).second && (!excludeBoxSelection_ || !excludeBoxSelection_(id)))
            ids.push_back(id);
    }
    bool removed = false;
    bool localChanged = false;
    for (const auto &id : ids)
    {
        if (isSubGraphNode(id))
        {
            if (subGraphNodeRemovedHandler_ && subGraphNodeRemovedHandler_(id))
            {
                std::erase_if(subGraphNodes_, [&id](const auto &node) { return node.id == id; });
                removed = localChanged = true;
            }
        }
        else if (const auto interfaceNode =
                     std::find_if(interfaceNodes_.cbegin(), interfaceNodes_.cend(),
                                  [&id](const auto &value) { return value.id == id; });
                 interfaceNode != interfaceNodes_.cend())
        {
            const auto portId = interfaceNode->portId;
            if (interfaceNodeRemovedHandler_ && interfaceNodeRemovedHandler_(id))
            {
                std::erase_if(logicalConnections_, [this, &portId](const auto &connection) {
                    if (connection.sourcePortId != portId && connection.destinationPortId != portId)
                        return false;
                    disconnectPortPair(connection.sourcePortId, connection.destinationPortId);
                    return true;
                });
                std::erase_if(interfaceNodes_, [&id](const auto &node) { return node.id == id; });
                removed = localChanged = true;
            }
        }
        else if (removeModuleNode_ && removeModuleNode_(id))
            removed = true;
    }
    if (localChanged)
    {
        setSnapshot(snapshot_);
        projectDirty_ = true;
    }
    return removed;
}

void PatchbayCanvas::setVstNodeDropHandler(
    std::function<bool(const QString &, std::uint32_t, const QString &, const QPointF &)> handler)
{
    vstNodeDropHandler_ = std::move(handler);
    setAcceptDrops(moduleNodeDropHandler_ != nullptr || vstNodeDropHandler_ != nullptr ||
                   subGraphNodeDropHandler_ != nullptr || interfaceNodeDropHandler_ != nullptr);
}

void PatchbayCanvas::refreshTheme()
{
    setBackgroundBrush(
        patchbayColor(QStringLiteral("surface-window"), activeCanvasTheme().background));
    const auto componentOpacity =
        WinJACKNexus::UI::ThemeBackground::componentOpacity(QStringLiteral("patchbay"));
    for (auto *item : scene()->items())
    {
        if (!item->parentItem())
            item->setOpacity(componentOpacity);
        if (auto *node = dynamic_cast<CanvasNode *>(item))
        {
            node->update();
            continue;
        }
        auto *line = qgraphicsitem_cast<QGraphicsPathItem *>(item);
        if (line == nullptr || !line->data(1).isValid())
            continue;
        const auto sourceId = line->data(1).toString().toStdString();
        const auto source =
            std::find_if(snapshot_.ports.cbegin(), snapshot_.ports.cend(),
                         [&sourceId](const PortInfo &port) { return port.id == sourceId; });
        if (source != snapshot_.ports.cend())
            line->setPen(QPen(wireColor(source->kind), 2.5, line->pen().style(), Qt::RoundCap));
    }
    scene()->update();
    viewport()->update();
}

void PatchbayCanvas::applyTheme(bool light)
{
    QFile stylesheet(QStringLiteral(":/patchbay/theme/style.css"));
    if (!stylesheet.open(QIODevice::ReadOnly | QIODevice::Text))
        return;

    const QString content = QString::fromUtf8(stylesheet.readAll());
    activeCanvasTheme() = loadCanvasTheme(content, light);
    const QString prefix = light ? QStringLiteral("light") : QStringLiteral("dark");
    QString applicationStyle = content;
    for (const auto &name : {QStringLiteral("window"), QStringLiteral("toolbar"),
                             QStringLiteral("text"), QStringLiteral("button-hover"),
                             QStringLiteral("toolbar-border"), QStringLiteral("button-border")})
        applicationStyle.replace(QLatin1Char('$') +
                                     name.toUpper().replace(QLatin1Char('-'), QLatin1Char('_')),
                                 themeValue(content, prefix + QLatin1Char('.') + name));
    // The host restores its theme before constructing the patchbay. Keep that
    // application stylesheet; legacy light/dark QSS is only a standalone fallback.
    if (auto *core = WinJACKNexus::UI::ThemeManager::installedThemeCore();
        !core || !core->isValid())
        qApp->setStyleSheet(applicationStyle);

    for (const auto *widget : qApp->topLevelWidgets())
    {
        for (auto *view : widget->findChildren<QGraphicsView *>())
            if (auto *canvas = dynamic_cast<PatchbayCanvas *>(view))
                canvas->refreshTheme();
    }
}

void PatchbayCanvas::setSearchQuery(const QString &query)
{
    searchQuery_ = query.trimmed();
    applySearchFilter();
}

void PatchbayCanvas::zoomIn()
{
    scale(1.2, 1.2);
    emit zoomChanged(transform().m11());
}

void PatchbayCanvas::zoomOut()
{
    scale(1.0 / 1.2, 1.0 / 1.2);
    emit zoomChanged(transform().m11());
}

void PatchbayCanvas::zoomReset()
{
    resetTransform();
    emit zoomChanged(transform().m11());
}

void PatchbayCanvas::zoomFit()
{
    const auto bounds = scene()->itemsBoundingRect();
    if (!bounds.isEmpty())
        fitInView(bounds.adjusted(-36.0, -36.0, 36.0, 36.0), Qt::KeepAspectRatio);
    emit zoomChanged(transform().m11());
}

void PatchbayCanvas::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && overviewRect().contains(event->pos()))
    {
        overviewDragWorld_ = overviewWorldBounds();
        const bool grabbedViewport = overviewViewportRect().contains(event->pos());
        overviewDragOffset_ = grabbedViewport ? mapToScene(viewport()->rect().center()) -
                                                    overviewScenePoint(event->pos())
                                              : QPointF{};
        overviewPanning_ = true;
        if (!grabbedViewport)
            centerOn(overviewScenePoint(event->pos()));
        viewport()->setCursor(Qt::ClosedHandCursor);
        viewport()->update();
        event->accept();
        return;
    }
    const bool blankCanvas = itemAt(event->pos()) == nullptr;
    if (event->button() == Qt::RightButton && blankCanvas)
    {
        suppressNextContextMenu_ = false;
        rightHoldPending_ = true;
        rightBoxSelecting_ = false;
        rightBoxOrigin_ = rightBoxCurrent_ = event->pos();
        const int serial = ++rightPressSerial_;
        QTimer::singleShot(400, this, [this, serial] {
            if (rightHoldPending_ && rightPressSerial_ == serial)
            {
                rightBoxSelecting_ = true;
                viewport()->update();
            }
        });
        event->accept();
        return;
    }
    if (event->button() == Qt::MiddleButton || (event->button() == Qt::LeftButton && blankCanvas))
    {
        panning_ = true;
        panningButton_ = event->button();
        panOrigin_ = event->pos();
        viewport()->setCursor(Qt::ClosedHandCursor);
        event->accept();
        return;
    }
    nodeDragActive_ = event->button() == Qt::LeftButton && itemAt(event->pos()) != nullptr &&
                      itemAt(event->pos())->data(0).isValid();
    QGraphicsView::mousePressEvent(event);
}

void PatchbayCanvas::mouseMoveEvent(QMouseEvent *event)
{
    if (overviewPanning_ && (event->buttons() & Qt::LeftButton))
    {
        centerOn(overviewScenePoint(event->pos()) + overviewDragOffset_);
        viewport()->update();
        event->accept();
        return;
    }
    if (rightHoldPending_ && (event->buttons() & Qt::RightButton))
    {
        rightBoxCurrent_ = event->pos();
        if (rightBoxSelecting_)
            viewport()->update();
        event->accept();
        return;
    }
    if (panning_)
    {
        const QPoint offset = event->pos() - panOrigin_;
        horizontalScrollBar()->setValue(horizontalScrollBar()->value() - offset.x());
        verticalScrollBar()->setValue(verticalScrollBar()->value() - offset.y());
        panOrigin_ = event->pos();
        event->accept();
        return;
    }
    QGraphicsView::mouseMoveEvent(event);
    updateConnectionPaths();
}

void PatchbayCanvas::mouseReleaseEvent(QMouseEvent *event)
{
    if (overviewPanning_ && event->button() == Qt::LeftButton)
    {
        overviewPanning_ = false;
        overviewDragWorld_ = {};
        viewport()->unsetCursor();
        event->accept();
        return;
    }
    if (rightHoldPending_ && event->button() == Qt::RightButton)
    {
        rightHoldPending_ = false;
        ++rightPressSerial_;
        if (rightBoxSelecting_)
        {
            rightBoxCurrent_ = event->pos();
            const auto rectangle = QRect(rightBoxOrigin_, rightBoxCurrent_).normalized();
            const auto bounds = mapToScene(rectangle).boundingRect();
            const QSignalBlocker blocker(scene());
            scene()->clearSelection();
            for (auto *item : scene()->items(bounds, Qt::IntersectsItemShape))
            {
                if (!item->data(0).isValid())
                    continue;
                const auto id = item->data(0).toString().toStdString();
                if (!excludeBoxSelection_ || !excludeBoxSelection_(id))
                    item->setSelected(true);
            }
            rightBoxSelecting_ = false;
            suppressNextContextMenu_ = true;
            viewport()->update();
            notifySelection();
        }
        event->accept();
        return;
    }
    if (panning_ && event->button() == panningButton_)
    {
        panning_ = false;
        panningButton_ = Qt::NoButton;
        viewport()->unsetCursor();
        event->accept();
        return;
    }

    QGraphicsView::mouseReleaseEvent(event);
    if (event->button() == Qt::LeftButton)
        nodeDragActive_ = false;
    updateClientPositions();
    updateConnectionPaths();
}

bool PatchbayCanvas::isNodeDragActive() const noexcept
{
    return nodeDragActive_ || connectionDragActive_ || !draggedPortId_.empty() ||
           portDragPreview_ != nullptr;
}

void PatchbayCanvas::contextMenuEvent(QContextMenuEvent *event)
{
    if (suppressNextContextMenu_)
    {
        suppressNextContextMenu_ = false;
        event->accept();
        return;
    }
    QMenu menu(this);
    const auto *item = itemAt(event->pos());
    if (item != nullptr && item->data(1).isValid())
    {
        const auto source = item->data(1).toString().toStdString();
        const auto destination = item->data(2).toString().toStdString();
        auto *disconnect = canvasAction(menu, "action.disconnect", "Disconnect");
        if (menu.exec(event->globalPos()) == disconnect)
            editConnection(source, destination, false);
        return;
    }

    if (item && item->data(0).isValid())
    {
        const auto id = item->data(0).toString().toStdString();
        const auto offline = [&] {
            return std::any_of(snapshot_.clients.begin(), snapshot_.clients.end(),
                               [&](const auto &client) { return client.id == id && !client.alive; });
        };
        if (offline())
        {
            auto *detect = canvasAction(menu, "action.redetect", "Detect again");
            auto *remove = canvasAction(menu, "action.remove", "Delete node");
            const auto *action = menu.exec(event->globalPos());
            if (action == detect || action == remove)
                offlineNodeAction(id, action == remove);
            return;
        }
    }

    // Keep the original scene point even while the native menu and file
    // picker move the mouse. The same command is available with a selection.
    const auto addImport = [this, &menu, at = mapToScene(event->pos())](const std::string &id = {}) {
        if (!rackFileHandler_)
            return;
        auto *action = canvasAction(menu, "rack.archive.import", "Import .wjnrack...");
        connect(action, &QAction::triggered, this, [this, id, at] {
            const auto position =
                id.empty() ? at : scene()->itemsBoundingRect().bottomLeft() + QPointF(0, 48);
            rackFileHandler_(id, position, false);
        });
    };
    const auto selectedItems = scene()->selectedItems();
    const auto selectedCount = std::count_if(
        selectedItems.cbegin(), selectedItems.cend(), [this](const auto *selectedItem) {
            if (!selectedItem->data(0).isValid())
                return false;
            const auto id = selectedItem->data(0).toString().toStdString();
            return !excludeBoxSelection_ || !excludeBoxSelection_(id);
        });
    if (selectedCount > 1 || (item == nullptr && selectedCount > 0))
    {
        auto *copySelected = canvasAction(menu, "action.copySelected", "Copy selected nodes");
        auto *removeSelected = canvasAction(menu, "action.removeSelected", "Delete selected nodes");
        QAction *pasteSelected =
            copiedNodes_.empty() ? nullptr : canvasAction(menu, "action.paste", "Paste nodes");
        if (!item)
            addImport();
        const auto *chosen = menu.exec(event->globalPos());
        if (chosen == copySelected)
            copySelectedNodes();
        else if (chosen == removeSelected)
            removeSelectedNodes();
        else if (chosen == pasteSelected)
            pasteCopiedNodes(mapToScene(event->pos()));
        return;
    }

    if (item != nullptr && item->data(0).isValid())
    {
        const auto id = item->data(0).toString().toStdString();
        const auto client = std::find_if(snapshot_.clients.cbegin(), snapshot_.clients.cend(),
                                         [&id](const ClientInfo &value) { return value.id == id; });
        const bool isModuleNode = isModuleNode_ && isModuleNode_(id) &&
                                  (!excludeBoxSelection_ || !excludeBoxSelection_(id));
        const bool canShowModuleGui =
            isModuleNode && (!canShowModuleNodeGui_ || canShowModuleNodeGui_(id));
        const bool isSubGraph = isSubGraphNode(id);
        const auto interfaceNode =
            std::find_if(interfaceNodes_.cbegin(), interfaceNodes_.cend(),
                         [&id](const auto &value) { return value.id == id; });
        const bool isInterfaceNode = interfaceNode != interfaceNodes_.cend();
        const bool canSplit =
            client != snapshot_.clients.cend() && !isSubGraph && clientCanSplit(snapshot_, id);
        auto *center = canvasAction(menu, "action.center", "Center on node");
        auto *openRack =
            isSubGraph && rackOpenHandler_ ? canvasAction(menu, "rack.open", "Open rack") : nullptr;
        auto *editGraph = isSubGraph && subGraphNodeDoubleClickHandler_
                              ? canvasAction(menu, "rack.editGraph", "Edit subgraph")
                              : nullptr;
        if (isSubGraph && subGraphDeviceMenu_)
        {
            auto *add = menu.addMenu(canvasText("rack.addDevice", "Add device"));
            connect(add, &QMenu::aboutToShow, this, [this, add, id] {
                if (add->isEmpty())
                    subGraphDeviceMenu_(*add, id);
            });
        }
        if (isSubGraph && rackFileHandler_)
        {
            auto *save = canvasAction(menu, "rack.archive.save", "Save rack as .wjnrack...");
            connect(save, &QAction::triggered, this, [this, id] { rackFileHandler_(id, {}, true); });
            addImport(id);
        }
        auto *rename = canvasAction(menu, "action.rename", "Rename node");
        QAction *split = nullptr;
        if (canSplit)
            split = canvasAction(menu, "action.splitJoin", "Split/join group");
        menu.addSeparator();
        auto *disconnectAll = canvasAction(menu, "action.disconnectAll", "Disconnect all");
        QAction *copy = nullptr;
        QAction *remove = nullptr;
        QAction *showGui = nullptr;
        if (isModuleNode || isSubGraph || isInterfaceNode)
        {
            menu.addSeparator();
            copy = canvasAction(menu, "action.copy", "Copy node");
            remove = canvasAction(menu, "action.remove", "Delete node");
            if (isModuleNode)
            {
                showGui = canvasAction(menu, "action.showGui", "Show module GUI");
                showGui->setEnabled(canShowModuleGui);
            }
        }
        const auto *selected = menu.exec(event->globalPos());
        if (!selected)
            return;
        if (selected == openRack)
            rackOpenHandler_(id);
        else if (selected == editGraph)
            subGraphNodeDoubleClickHandler_(id);
        else if (selected == center)
        {
            centerOn(item);
        }
        else if (selected == rename)
        {
            const auto subGraph = std::find_if(subGraphNodes_.cbegin(), subGraphNodes_.cend(),
                                               [&id](const auto &value) { return value.id == id; });
            if (subGraph != subGraphNodes_.cend())
            {
                bool accepted = false;
                const auto name =
                    PatchbayDialogs::text(this, "dialog.renameSubgraph", "Rename subgraph",
                                          "graph.name", "Subgraph name", subGraph->name, &accepted);
                if (accepted)
                    renameSubGraph(id, name);
                return;
            }
            const auto interfaceNode =
                std::find_if(interfaceNodes_.begin(), interfaceNodes_.end(),
                             [&id](const auto &value) { return value.id == id; });
            if (interfaceNode != interfaceNodes_.end())
            {
                bool accepted = false;
                const auto name =
                    PatchbayDialogs::text(this, "dialog.renameInterface",
                                          "Rename subgraph interface", "interface.name",
                                          "Interface name", interfaceNode->name, &accepted)
                        .trimmed();
                if (accepted && !name.isEmpty() && name != interfaceNode->name)
                {
                    interfaceNode->name = name;
                    const auto port = std::find_if(snapshot_.ports.begin(), snapshot_.ports.end(),
                                                   [&interfaceNode](const auto &value) {
                                                       return value.id == interfaceNode->portId;
                                                   });
                    if (port != snapshot_.ports.end())
                        port->alias = name.toStdString();
                    const auto client =
                        std::find_if(snapshot_.clients.begin(), snapshot_.clients.end(),
                                     [&id](const auto &value) { return value.id == id; });
                    if (client != snapshot_.clients.end())
                    {
                        client->name = name.toStdString();
                        client->alias = client->name;
                    }
                    setSnapshot(snapshot_);
                    projectDirty_ = true;
                    if (interfaceNodeRenamedHandler_)
                        interfaceNodeRenamedHandler_(id, name);
                }
                return;
            }
            const auto mutableClient =
                std::find_if(snapshot_.clients.begin(), snapshot_.clients.end(),
                             [&id](const ClientInfo &value) { return value.id == id; });
            if (mutableClient != snapshot_.clients.end())
            {
                bool accepted = false;
                const auto alias = PatchbayDialogs::text(
                    this, "action.rename", "Rename node", "node.displayName", "Display name",
                    QString::fromStdString(mutableClient->alias), &accepted);
                if (accepted && !alias.trimmed().isEmpty())
                {
                    mutableClient->alias = alias.trimmed().toStdString();
                    setSnapshot(snapshot_);
                    projectDirty_ = true;
                }
            }
        }
        else if (selected == split && canSplit)
        {
            const auto mutableClient =
                std::find_if(snapshot_.clients.begin(), snapshot_.clients.end(),
                             [&id](const ClientInfo &value) { return value.id == id; });
            if (mutableClient != snapshot_.clients.end())
            {
                mutableClient->split = !mutableClient->split;
                auto settings = patchbaySettings();
                settings.setValue(QStringLiteral("layout/%1/split").arg(QString::fromStdString(id)),
                                  mutableClient->split);
                setSnapshot(snapshot_);
                projectDirty_ = true;
            }
        }
        else if (selected == disconnectAll)
        {
            const auto connections = snapshot_.connections;
            const auto belongs = [&](const auto &portId) {
                return std::any_of(snapshot_.ports.begin(), snapshot_.ports.end(), [&](const auto &port) {
                    return port.id == portId && port.clientId == id;
                });
            };
            for (const auto &edge : connections)
                if (belongs(edge.sourcePortId) || belongs(edge.destinationPortId))
                    editConnection(edge.sourcePortId, edge.destinationPortId, false);
        }
        else if (selected == copy)
        {
            copiedNodes_.clear();
            if (isSubGraph)
            {
                copiedSubGraphName_ = subGraphName(id);
                copiedInterfaceType_.clear();
            }
            else if (isInterfaceNode)
            {
                copiedInterfaceType_ = interfaceNode->type;
                copiedSubGraphName_.clear();
            }
            else if (copyModuleNode_)
            {
                copyModuleNode_(id);
            }
        }
        else if (selected == remove)
        {
            if (isSubGraph)
            {
                if (subGraphNodeRemovedHandler_ && subGraphNodeRemovedHandler_(id))
                {
                    std::erase_if(subGraphNodes_,
                                  [&id](const auto &node) { return node.id == id; });
                    setSnapshot(snapshot_);
                    projectDirty_ = true;
                }
            }
            else if (isInterfaceNode)
            {
                if (interfaceNodeRemovedHandler_ && interfaceNodeRemovedHandler_(id))
                {
                    const auto portId = interfaceNode->portId;
                    std::vector<ConnectionInfo> disconnected;
                    std::erase_if(logicalConnections_,
                                  [&portId, &disconnected](const auto &connection) {
                                      const bool matches = connection.sourcePortId == portId ||
                                                           connection.destinationPortId == portId;
                                      if (matches)
                                          disconnected.push_back(connection);
                                      return matches;
                                  });
                    for (const auto &connection : disconnected)
                        disconnectPortPair(connection.sourcePortId, connection.destinationPortId);
                    std::erase_if(interfaceNodes_,
                                  [&id](const auto &node) { return node.id == id; });
                    setSnapshot(snapshot_);
                    projectDirty_ = true;
                }
            }
            else if (removeModuleNode_)
            {
                removeModuleNode_(id);
            }
        }
        else if (selected == showGui)
        {
            if (isModuleNode && showModuleNodeGui_)
                showModuleNodeGui_(id, window());
        }
        return;
    }

    if (nodeAddMenuHandler_)
    {
        auto *add = menu.addMenu(canvasText("action.addNode", "Add node"));
        nodeAddMenuHandler_(*add, mapToScene(event->pos()));
    }
    addImport();
    auto *fit = canvasAction(menu, "action.fitAll", "Fit all nodes");
    auto *reset = canvasAction(menu, "action.resetZoom", "Reset zoom");
    QAction *paste = nullptr;
    if (!copiedNodes_.empty() || !copiedSubGraphName_.isEmpty() ||
        !copiedInterfaceType_.isEmpty() || pasteModuleNode_ != nullptr)
        paste = canvasAction(menu, "action.paste", "Paste nodes");
    const auto *selected = menu.exec(event->globalPos());
    if (selected == fit)
        zoomFit();
    else if (selected == reset)
        zoomReset();
    else if (selected == paste)
        pasteCopiedNodes(mapToScene(event->pos()));
}

void PatchbayCanvas::keyPressEvent(QKeyEvent *event)
{
    if (cableUndo_ && (event->matches(QKeySequence::Undo) || event->matches(QKeySequence::Redo)))
    {
        cableUndo_(event->matches(QKeySequence::Redo));
        event->accept();
        return;
    }
    if (event->matches(QKeySequence::Copy) && copySelectedNodes())
    {
        event->accept();
        return;
    }
    if (event->matches(QKeySequence::Paste))
    {
        auto point = viewport()->mapFromGlobal(QCursor::pos());
        if (!viewport()->rect().contains(point))
            point = viewport()->rect().center();
        if (pasteCopiedNodes(mapToScene(point)))
        {
            event->accept();
            return;
        }
    }
    if (event->key() == Qt::Key_Delete && removeSelectedNodes())
    {
        event->accept();
        return;
    }
    QGraphicsView::keyPressEvent(event);
}

void PatchbayCanvas::wheelEvent(QWheelEvent *event)
{
    const qreal currentScale = transform().m11();
    const qreal factor = event->angleDelta().y() >= 0 ? 1.15 : 1.0 / 1.15;
    if ((factor > 1.0 && currentScale >= 3.0) || (factor < 1.0 && currentScale <= 0.2))
    {
        event->accept();
        return;
    }
    setTransformationAnchor(QGraphicsView::AnchorUnderMouse);
    scale(factor, factor);
    emit zoomChanged(transform().m11());
    event->accept();
}

bool PatchbayCanvas::canConnectPorts(const std::string &source, const std::string &destination) const
{
    if (editingCable_ || source.empty() || destination.empty() || source == destination)
        return false;
    auto find = [&](const std::string &id) {
        return std::find_if(snapshot_.ports.begin(), snapshot_.ports.end(),
                            [&](const auto &port) { return port.id == id; });
    };
    const auto from = find(source), to = find(destination);
    if (from == snapshot_.ports.end() || to == snapshot_.ports.end() || !from->alive || !to->alive ||
        from->direction != Direction::output || to->direction != Direction::input ||
        from->kind == PortKind::unknown || from->kind != to->kind || from->clientId == to->clientId)
        return false;
    const auto occupied = [&](const auto &edges) {
        return std::any_of(edges.begin(), edges.end(), [&](const auto &edge) {
            return edge.sourcePortId == source || edge.destinationPortId == destination;
        });
    };
    if (occupied(snapshot_.connections) || occupied(logicalConnections_) ||
        occupied(pendingLogicalConnections_) || occupied(savedJackConnections_))
        return false;
    return !connectionValidator_ || connectionValidator_(source, destination);
}

bool PatchbayCanvas::editConnection(std::string source, std::string destination, bool connect, bool record)
{
    if (editingCable_ || (connect && !canConnectPorts(source, destination)))
        return false;
    const auto matches = [&](const auto &edge) {
        return edge.sourcePortId == source && edge.destinationPortId == destination;
    };
    const auto contains = [&](const auto &edges) {
        return std::any_of(edges.begin(), edges.end(), matches);
    };
    const auto valid = std::find_if(snapshot_.connections.begin(), snapshot_.connections.end(), matches);
    if (!connect && valid == snapshot_.connections.end() && !contains(pendingLogicalConnections_) &&
        !contains(logicalConnections_) && !contains(savedJackConnections_))
        return false;
    const auto project = rackGeneration_;
    const bool offline = !connect && std::any_of(snapshot_.ports.begin(), snapshot_.ports.end(),
        [&](const auto &port) { return !port.alive && (port.id == source || port.id == destination); });
    const bool pending = offline || contains(pendingLogicalConnections_) ||
                         (valid != snapshot_.connections.end() && !valid->alive) ||
                         (valid == snapshot_.connections.end() && contains(savedJackConnections_));
    {
        QScopedValueRollback<bool> lock(editingCable_, true);
        if (connect ? !connectPortPair(source, destination)
                    : (!pending && !disconnectPortPair(source, destination)))
            return false;
    }
    if (project != rackGeneration_)
        return false;
    if (connect)
    {
        const ConnectionInfo connection{source, destination};
        if (!contains(snapshot_.connections))
            snapshot_.connections.push_back(connection);
        if (sceneContext_.isSubGraph)
            rememberLogicalConnection(connection);
    }
    else
    {
        std::erase_if(snapshot_.connections, matches);
        std::erase_if(pendingLogicalConnections_, matches);
        forgetLogicalConnection(source, destination);
        forgetSavedJackConnection(source, destination);
    }
    pendingPortId_.clear();
    projectDirty_ = true;
    invalidateRack();
    // Repainting the scene here would delete the graphics item delivering
    // its mouse-release event. The authoritative snapshot is already current.
    scheduleSnapshotRefresh();
    if (record && !pending)
        Q_EMIT connectionEdited(QString::fromStdString(source), QString::fromStdString(destination), connect);
    return true;
}

void PatchbayCanvas::activatePort(const std::string &portId)
{
    const auto findPort = [this](const std::string &id) {
        return std::find_if(snapshot_.ports.cbegin(), snapshot_.ports.cend(),
                            [&id](const PortInfo &port) { return port.id == id; });
    };
    const auto port = findPort(portId);
    if (port == snapshot_.ports.cend())
        return;
    if (pendingPortId_.empty())
    {
        pendingPortId_ = portId;
        return;
    }

    const auto pending = findPort(pendingPortId_);
    if (pending == snapshot_.ports.cend() || pending->direction == port->direction ||
        pending->kind != port->kind)
    {
        pendingPortId_ = portId;
        return;
    }
    if (pending->clientId == port->clientId)
    {
        pendingPortId_.clear();
        return;
    }

    const auto &source = pending->direction == Direction::output ? *pending : *port;
    const auto &destination = pending->direction == Direction::input ? *pending : *port;
    pendingPortId_.clear();
    editConnection(source.id, destination.id, true);
}

namespace
{
constexpr int beforeDragOpacity = 6;
constexpr int dragFade = 7;

void focusDrag(PatchbayCanvas &canvas, const std::string &source, const CanvasNode *target,
               const QGraphicsPathItem *hidden, bool begin)
{
    const auto fade = begin ? WinJACKNexus::UI::Controls::RackStyle(canvas).cableUnselectedOpacity : 1.0;
    for (auto *item : canvas.scene()->items())
    {
        auto *node = dynamic_cast<CanvasNode *>(item);
        if (!node && !dynamic_cast<CanvasConnection *>(item))
            continue;
        if (begin)
        {
            item->setData(beforeDragOpacity, item->opacity());
            item->setData(dragFade, fade);
        }
        const auto original = item->data(beforeDragOpacity);
        if (!original.isValid())
            continue;
        if (source.empty())
        {
            item->setOpacity(original.toReal());
            item->setData(beforeDragOpacity, {});
            item->setData(dragFade, {});
            continue;
        }
        const bool active = node && (node == target || node->containsPort(source));
        const auto factor = active ? 1.0 : item->data(dragFade).toReal();
        item->setOpacity(item == hidden ? 0.0 : original.toReal() * factor);
    }
}
} // namespace

void PatchbayCanvas::beginPortDrag(const std::string &portId, const QPointF &position)
{
    const auto port = std::find_if(snapshot_.ports.cbegin(), snapshot_.ports.cend(),
                                   [&portId](const PortInfo &value) { return value.id == portId; });
    if (port == snapshot_.ports.cend())
        return;

    draggedPortId_ = portId;
    focusDrag(*this, portId, nullptr, nullptr, true);
    if (portDragPreview_ != nullptr)
    {
        scene()->removeItem(portDragPreview_);
        delete portDragPreview_;
    }
    portDragPreview_ = new QGraphicsPathItem(connectionPath(position, position));
    portDragPreview_->setPen(QPen(wireColor(port->kind), 2.5, Qt::DashLine, Qt::RoundCap));
    portDragPreview_->setZValue(-0.5);
    scene()->addItem(portDragPreview_);
}

void PatchbayCanvas::beginConnectionDrag(const std::string &sourcePortId,
                                         const std::string &destinationPortId,
                                         const QPointF &position)
{
    const auto source =
        std::find_if(snapshot_.ports.cbegin(), snapshot_.ports.cend(),
                     [&sourcePortId](const PortInfo &port) { return port.id == sourcePortId; });
    if (source == snapshot_.ports.cend())
        return;

    draggedConnectionSourcePortId_ = sourcePortId;
    draggedConnectionDestinationPortId_ = destinationPortId;
    connectionDragActive_ = true;
    connectionDragMoved_ = false;
    draggedConnectionLine_ = nullptr;
    for (auto *item : scene()->items())
    {
        if (item->data(1).toString().toStdString() == sourcePortId &&
            item->data(2).toString().toStdString() == destinationPortId)
        {
            draggedConnectionLine_ = qgraphicsitem_cast<QGraphicsPathItem *>(item);
            break;
        }
    }
    focusDrag(*this, sourcePortId, nullptr, draggedConnectionLine_, true);

    CanvasNode *sourceNode = nullptr;
    for (auto *item : scene()->items())
    {
        if (auto *node = dynamic_cast<CanvasNode *>(item);
            node != nullptr && node->containsPort(sourcePortId))
        {
            sourceNode = node;
            break;
        }
    }
    const auto sourcePosition =
        sourceNode == nullptr ? position : sourceNode->portPosition(sourcePortId);
    portDragPreview_ = new QGraphicsPathItem(connectionPath(sourcePosition, position));
    portDragPreview_->setPen(QPen(wireColor(source->kind), 2.5, Qt::DashLine, Qt::RoundCap));
    portDragPreview_->setZValue(-0.5);
    scene()->addItem(portDragPreview_);
}

void PatchbayCanvas::updateConnectionDrag(const QPointF &position)
{
    if (!connectionDragActive_ || portDragPreview_ == nullptr)
        return;
    connectionDragMoved_ = true;
    const auto source = std::find_if(
        snapshot_.ports.cbegin(), snapshot_.ports.cend(),
        [this](const PortInfo &port) { return port.id == draggedConnectionSourcePortId_; });
    if (source == snapshot_.ports.cend())
        return;
    const auto *node = dynamic_cast<CanvasNode *>(scene()->itemAt(position, QTransform()));
    focusDrag(*this, source->id, node, draggedConnectionLine_, false);
    const bool compatible = !node;
    CanvasNode *sourceNode = nullptr;
    for (auto *item : scene()->items())
    {
        if (auto *candidate = dynamic_cast<CanvasNode *>(item);
            candidate != nullptr && candidate->containsPort(source->id))
        {
            sourceNode = candidate;
            break;
        }
    }
    portDragPreview_->setPen(QPen(
        wireColor(source->kind, compatible ? QStringLiteral("color") : QStringLiteral("invalid")),
        2.5, compatible ? Qt::SolidLine : Qt::DashLine, Qt::RoundCap));
    portDragPreview_->setPath(connectionPath(
        sourceNode == nullptr ? position : sourceNode->portPosition(source->id), position));
}

void PatchbayCanvas::finishConnectionDrag(const QPointF &position)
{
    if (!connectionDragActive_)
        return;
    connectionDragActive_ = false;
    const auto wasMoved = connectionDragMoved_;
    connectionDragMoved_ = false;
    const auto sourceId = std::exchange(draggedConnectionSourcePortId_, {});
    const auto oldDestinationId = std::exchange(draggedConnectionDestinationPortId_, {});
    if (portDragPreview_ != nullptr)
    {
        scene()->removeItem(portDragPreview_);
        delete portDragPreview_;
        portDragPreview_ = nullptr;
    }
    focusDrag(*this, {}, nullptr, nullptr, false);
    draggedConnectionLine_ = nullptr;

    if (!wasMoved)
        return;

    const auto *node = dynamic_cast<CanvasNode *>(scene()->itemAt(position, QTransform()));
    const auto targetId = node == nullptr ? std::string() : node->portIdAt(position);
    if (targetId.empty() && !node && viewport()->rect().contains(mapFromScene(position)))
        editConnection(sourceId, oldDestinationId, false);
}

void PatchbayCanvas::updatePortDrag(const QPointF &position)
{
    if (draggedPortId_.empty() || portDragPreview_ == nullptr)
        return;
    const auto source =
        std::find_if(snapshot_.ports.cbegin(), snapshot_.ports.cend(),
                     [this](const PortInfo &port) { return port.id == draggedPortId_; });
    if (source == snapshot_.ports.cend())
        return;
    const auto *node = dynamic_cast<CanvasNode *>(scene()->itemAt(position, QTransform()));
    focusDrag(*this, source->id, node, nullptr, false);
    const auto targetId = node == nullptr ? std::string() : node->portIdAt(position);
    const auto target =
        std::find_if(snapshot_.ports.cbegin(), snapshot_.ports.cend(),
                     [&targetId](const PortInfo &port) { return port.id == targetId; });
    const bool compatible = target != snapshot_.ports.cend() &&
        (source->direction == Direction::output ? canConnectPorts(source->id, targetId)
                                                                    : canConnectPorts(targetId, source->id));
    CanvasNode *sourceNode = nullptr;
    for (auto *item : scene()->items())
    {
        if (auto *candidate = dynamic_cast<CanvasNode *>(item);
            candidate != nullptr && candidate->containsPort(source->id))
        {
            sourceNode = candidate;
            break;
        }
    }
    portDragPreview_->setPen(QPen(
        wireColor(source->kind, compatible ? QStringLiteral("color") : QStringLiteral("invalid")),
        2.5, compatible ? Qt::SolidLine : Qt::DashLine, Qt::RoundCap));
    portDragPreview_->setPath(connectionPath(
        sourceNode == nullptr ? position : sourceNode->portPosition(source->id), position));
}

void PatchbayCanvas::finishPortDrag(const QPointF &position)
{
    if (draggedPortId_.empty())
        return;
    const auto sourceId = std::exchange(draggedPortId_, {});
    focusDrag(*this, {}, nullptr, nullptr, false);
    if (portDragPreview_ != nullptr)
    {
        scene()->removeItem(portDragPreview_);
        delete portDragPreview_;
        portDragPreview_ = nullptr;
    }
    const auto *node = dynamic_cast<CanvasNode *>(scene()->itemAt(position, QTransform()));
    const auto targetId = node == nullptr ? std::string() : node->portIdAt(position);
    if (targetId.empty() || targetId == sourceId)
    {
        activatePort(sourceId);
        return;
    }

    const auto findPort = [this](const std::string &id) {
        return std::find_if(snapshot_.ports.cbegin(), snapshot_.ports.cend(),
                            [&id](const PortInfo &port) { return port.id == id; });
    };
    const auto source = findPort(sourceId);
    const auto target = findPort(targetId);
    if (source == snapshot_.ports.cend() || target == snapshot_.ports.cend() ||
        source->direction == target->direction || source->kind != target->kind ||
        source->clientId == target->clientId)
        return;
    const auto &output = source->direction == Direction::output ? *source : *target;
    const auto &input = source->direction == Direction::input ? *source : *target;
    pendingPortId_.clear();
    editConnection(output.id, input.id, true);
}

void PatchbayCanvas::updateConnectionPaths()
{
    const auto findNode = [this](const std::string &portId) {
        for (auto *item : scene()->items())
        {
            if (auto *node = dynamic_cast<CanvasNode *>(item);
                node != nullptr && node->containsPort(portId))
                return node;
        }
        return static_cast<CanvasNode *>(nullptr);
    };
    for (auto *item : scene()->items())
    {
        if (!item->data(1).isValid())
            continue;
        auto *line = qgraphicsitem_cast<QGraphicsPathItem *>(item);
        if (line == nullptr)
            continue;
        const auto sourceId = item->data(1).toString().toStdString();
        const auto destinationId = item->data(2).toString().toStdString();
        const auto *source = findNode(sourceId);
        const auto *destination = findNode(destinationId);
        if (source != nullptr && destination != nullptr)
            line->setPath(connectionPath(source->portPosition(sourceId),
                                         destination->portPosition(destinationId)));
    }
}

void PatchbayCanvas::scheduleSnapshotRefresh()
{
    if (snapshotRefreshPending_)
        return;
    snapshotRefreshPending_ = true;
    QTimer::singleShot(0, this, [this] {
        snapshotRefreshPending_ = false;
        setSnapshot(snapshot_);
    });
}

void PatchbayCanvas::cancelDragState()
{
    if (portDragPreview_)
        focusDrag(*this, {}, nullptr, nullptr, false);
    if (portDragPreview_ != nullptr)
    {
        scene()->removeItem(portDragPreview_);
        delete portDragPreview_;
    }
    draggedPortId_.clear();
    draggedConnectionSourcePortId_.clear();
    draggedConnectionDestinationPortId_.clear();
    portDragPreview_ = nullptr;
    draggedConnectionLine_ = nullptr;
    nodeDragActive_ = false;
    connectionDragActive_ = false;
    connectionDragMoved_ = false;
}

bool PatchbayCanvas::connectPortPair(const std::string &sourcePortId,
                                     const std::string &destinationPortId)
{
    return !connectionConnectHandler_ || connectionConnectHandler_(sourcePortId, destinationPortId);
}

bool PatchbayCanvas::disconnectPortPair(const std::string &sourcePortId,
                                        const std::string &destinationPortId)
{
    return !connectionDisconnectHandler_ ||
           connectionDisconnectHandler_(sourcePortId, destinationPortId);
}

void PatchbayCanvas::rememberLogicalConnection(const ConnectionInfo &connection)
{
    const auto exists = std::any_of(
        logicalConnections_.cbegin(), logicalConnections_.cend(), [&connection](const auto &value) {
            return value.sourcePortId == connection.sourcePortId &&
                   value.destinationPortId == connection.destinationPortId;
        });
    if (!exists)
        logicalConnections_.push_back(connection);
}

void PatchbayCanvas::forgetLogicalConnection(const std::string &sourcePortId,
                                             const std::string &destinationPortId)
{
    std::erase_if(logicalConnections_, [&sourcePortId, &destinationPortId](const auto &connection) {
        return connection.sourcePortId == sourcePortId &&
               connection.destinationPortId == destinationPortId;
    });
}

void PatchbayCanvas::retryPendingLogicalConnections()
{
    std::vector<ConnectionInfo> pending;
    pending.swap(pendingLogicalConnections_);
    for (const auto &connection : pending)
    {
        if (!connection.alive)
        {
            pendingLogicalConnections_.push_back(connection);
            continue;
        }
        if (connectionConnectHandler_ &&
            connectionConnectHandler_(connection.sourcePortId, connection.destinationPortId))
        {
            rememberLogicalConnection(connection);
        }
        else
        {
            pendingLogicalConnections_.push_back(connection);
        }
    }
    if (!pendingLogicalConnections_.empty() && ++logicalConnectionRestoreRetries_ < 5)
    {
        QTimer::singleShot(100, this, [this, generation = rackGeneration_] {
            if (generation != rackGeneration_)
                return;
            retryPendingLogicalConnections();
            setSnapshot(snapshot_);
        });
    }
}

void PatchbayCanvas::applySearchFilter()
{
    const auto query = searchQuery_.toLower();
    for (auto *item : scene()->items())
    {
        if (!item->data(0).isValid())
            continue;
        const auto id = item->data(0).toString().toStdString();
        const auto client = std::find_if(snapshot_.clients.cbegin(), snapshot_.clients.cend(),
                                         [&id](const ClientInfo &value) { return value.id == id; });
        const auto subGraph = std::find_if(subGraphNodes_.cbegin(), subGraphNodes_.cend(),
                                           [&id](const auto &value) { return value.id == id; });
        QString searchable =
            client != snapshot_.clients.cend()
                ? QString::fromStdString(client->name + " " + client->alias).toLower()
            : subGraph != subGraphNodes_.cend() ? subGraph->name.toLower()
                                                : QString();
        for (const auto &port : snapshot_.ports)
        {
            if (port.clientId == id)
                searchable += QLatin1Char(' ') +
                              QString::fromStdString(port.name + " " + port.alias).toLower();
        }
        const bool match = query.isEmpty() || searchable.contains(query);
        item->setVisible(match);
        item->setOpacity(match ? 1.0 : 0.2);
    }
}

void PatchbayCanvas::updateClientPositions()
{
    bool changed = false;
    for (auto *item : scene()->items())
    {
        if (!item->data(0).isValid())
            continue;
        const auto id = item->data(0).toString().toStdString();
        const auto subGraph = std::find_if(subGraphNodes_.begin(), subGraphNodes_.end(),
                                           [&id](auto &value) { return value.id == id; });
        if (subGraph != subGraphNodes_.end())
        {
            if (subGraph->position == item->pos())
                continue;
            subGraph->position = item->pos();
            changed = true;
            continue;
        }
        const auto interfaceNode = std::find_if(interfaceNodes_.begin(), interfaceNodes_.end(),
                                                [&id](auto &value) { return value.id == id; });
        if (interfaceNode != interfaceNodes_.end())
        {
            if (interfaceNode->position == item->pos())
                continue;
            interfaceNode->position = item->pos();
            auto settings = patchbaySettings();
            settings.setValue(QStringLiteral("layout/%1/x").arg(QString::fromStdString(id)),
                              item->pos().x());
            settings.setValue(QStringLiteral("layout/%1/y").arg(QString::fromStdString(id)),
                              item->pos().y());
            changed = true;
            continue;
        }
        if (item->data(4).isValid() && item->data(4).toPointF() == item->pos())
            continue;
        const auto client = std::find_if(snapshot_.clients.begin(), snapshot_.clients.end(),
                                         [&id](const ClientInfo &value) { return value.id == id; });
        if (client != snapshot_.clients.end())
        {
            auto settings = patchbaySettings();
            const auto layoutKey = item->data(3).toString();
            settings.setValue(QStringLiteral("layout/%1/x").arg(layoutKey), item->pos().x());
            settings.setValue(QStringLiteral("layout/%1/y").arg(layoutKey), item->pos().y());
            if (layoutKey == QString::fromStdString(id))
            {
                client->x = item->pos().x();
                client->y = item->pos().y();
            }
            changed = true;
        }
    }
    if (changed)
    {
        setSnapshot(snapshot_);
        projectDirty_ = true;
    }
}

void PatchbayCanvas::notifySelection()
{
    if (!nodeSelectionHandler_)
        return;

    for (auto *item : scene()->selectedItems())
    {
        if (item->data(0).isValid())
        {
            selectedNodeId_ = item->data(0).toString().toStdString();
            nodeSelectionHandler_(selectedNodeId_);
            return;
        }
    }
    selectedNodeId_.clear();
    nodeSelectionHandler_({});
}

void PatchbayCanvas::dragEnterEvent(QDragEnterEvent *event)
{
    QString interfaceType;
    if (interfaceNodeDropHandler_ && readInterfaceNodeMimeData(event->mimeData(), interfaceType))
    {
        event->acceptProposedAction();
        return;
    }
    QString subGraphName;
    if (subGraphNodeDropHandler_ && readSubGraphNodeMimeData(event->mimeData(), subGraphName))
    {
        event->acceptProposedAction();
        return;
    }
    QString modulePath;
    std::uint32_t index = 0;
    QString vstSettings;
    if (vstNodeDropHandler_ &&
        readVstNodeMimeData(event->mimeData(), modulePath, index, vstSettings))
    {
        event->acceptProposedAction();
        return;
    }
    if (moduleNodeDropHandler_ && readModuleNodeMimeData(event->mimeData(), modulePath, index))
    {
        event->acceptProposedAction();
        return;
    }
    QGraphicsView::dragEnterEvent(event);
}

void PatchbayCanvas::dragMoveEvent(QDragMoveEvent *event)
{
    QString interfaceType;
    if (interfaceNodeDropHandler_ && readInterfaceNodeMimeData(event->mimeData(), interfaceType))
    {
        event->acceptProposedAction();
        return;
    }
    QString subGraphName;
    if (subGraphNodeDropHandler_ && readSubGraphNodeMimeData(event->mimeData(), subGraphName))
    {
        event->acceptProposedAction();
        return;
    }
    QString modulePath;
    std::uint32_t index = 0;
    QString vstSettings;
    if (vstNodeDropHandler_ &&
        readVstNodeMimeData(event->mimeData(), modulePath, index, vstSettings))
    {
        event->acceptProposedAction();
        return;
    }
    if (moduleNodeDropHandler_ && readModuleNodeMimeData(event->mimeData(), modulePath, index))
    {
        event->acceptProposedAction();
        return;
    }
    QGraphicsView::dragMoveEvent(event);
}

void PatchbayCanvas::dropEvent(QDropEvent *event)
{
    QString interfaceType;
    if (interfaceNodeDropHandler_ && readInterfaceNodeMimeData(event->mimeData(), interfaceType))
    {
        if (interfaceNodeDropHandler_(interfaceType, mapToScene(event->position().toPoint())))
            event->acceptProposedAction();
        else
            event->ignore();
        return;
    }
    QString subGraphName;
    if (subGraphNodeDropHandler_ && readSubGraphNodeMimeData(event->mimeData(), subGraphName))
    {
        if (subGraphNodeDropHandler_(subGraphName, mapToScene(event->position().toPoint())))
            event->acceptProposedAction();
        else
            event->ignore();
        return;
    }
    QString modulePath;
    std::uint32_t index = 0;
    QString vstSettings;
    if (vstNodeDropHandler_ &&
        readVstNodeMimeData(event->mimeData(), modulePath, index, vstSettings))
    {
        if (vstNodeDropHandler_(modulePath, index, vstSettings,
                                mapToScene(event->position().toPoint())))
            event->acceptProposedAction();
        else
            event->ignore();
        return;
    }
    if (moduleNodeDropHandler_ && readModuleNodeMimeData(event->mimeData(), modulePath, index))
    {
        if (moduleNodeDropHandler_(modulePath, index, mapToScene(event->position().toPoint())))
            event->acceptProposedAction();
        else
            event->ignore();
        return;
    }
    QGraphicsView::dropEvent(event);
}

void PatchbayCanvas::forgetSavedJackConnection(const std::string &sourcePortId,
                                               const std::string &destinationPortId)
{
    std::erase_if(savedJackConnections_,
                  [&sourcePortId, &destinationPortId](const auto &connection) {
                      return connection.sourcePortId == sourcePortId &&
                             connection.destinationPortId == destinationPortId;
                  });
}

QJsonObject PatchbayCanvas::meterbridgeProjectState() const
{
    return meterbridgeProjectState_;
}
