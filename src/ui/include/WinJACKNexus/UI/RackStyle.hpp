// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <WinJACKNexus/UI/Controls.hpp>
#include <QIcon>

namespace WinJACKNexus::UI::Controls
{
// One theme snapshot for both the rack and the detached splitter panel.
struct WINJACK_UI_API RackStyle
{
    enum class Icon
    {
        rack,
        graph,
        addKnob,
        editor,
        parameters,
        more,
        window,
        configure,
        handle,
        undo,
        redo,
        remove,
        file,
        play,
        stop,
        front,
        rear,
        addDevice
    };
    enum class Face
    {
        title,
        label,
        readout
    };
    explicit RackStyle(const QWidget &owner);
    QIcon icon(Icon kind) const;
    void apply(QAbstractButton *button) const;
    PowerButton *powerButton(QWidget *parent) const;
    IconActionButton *rockerButton(QWidget *parent) const;
    void drawDcPlug(QPainter &painter, QPointF center) const;
    void drawSegmentNumber(QPainter &p, const QRectF &bounds, const QString &number,
                           const QColor &color) const;
    void drawLoadDisplay(QPainter &p, const QRectF &bounds, const QString &label,
                         std::span<const float> history, const QColor &color, bool physical) const;
    QFont font(Face face, bool bold = false) const;
    static constexpr int pitch = 20;
    static constexpr int gutter = 4;
    static constexpr int bar = 12;
    static constexpr int portsPerStrip = 16;
    static constexpr int normalWidth = 668;
    static constexpr int deviceHeight = 156;
    static constexpr int pluginHeight = 196;
    static constexpr int toolbar = 48;
    static constexpr int heading = 36;
    static constexpr int status = 36;
    static constexpr int actionSize = 30;
    static constexpr int dcWidth = 80;
    QColor bg;
    QColor rail;
    QColor slot;
    QColor screw;
    QColor blank;
    QColor front;
    QColor rear;
    QColor header;
    QColor edge;
    QColor border;
    QColor text;
    QColor muted;
    QColor accent;
    QColor amber;
    QColor danger;
    QColor success;
    QColor in;
    QColor out;
    QColor plug;
    QColor boundary;
    QColor cableAudio;
    QColor cableMidi;
    QColor cableControl;
    QColor cableShadow;
    QColor cableFocus;
    QColor cableMuted;
    QColor cableHighlight;
    QColor socketWall;
    QColor socketRim;
    QColor plugShell;
    QColor plugMetal;
    QColor plugMetalLight;
    QColor plugBoot;
    QColor plugRib;
    QColor plugShadow;
    QColor plugHighlight;
    QColor plugInsulator;
    QColor cablePreview;
    QColor cableHover;
    QColor cableEdge;
    QColor cableInvalid;
    QColor cableMidiFocus;
    QColor cableMidiHover;
    QColor cableMidiMuted;
    QColor plate;
    QColor plateInk;
    QColor plateLabel;
    QColor plateEdge;
    QColor dcSocket;
    QColor dcSocketRim;
    QColor dcHousing;
    QColor dcGrip;
    QColor dcCollar;
    QColor dcCable;
    QColor dcShadow;
    QColor dcShine;
    QColor pilotRim;
    QColor pilotLit;
    QColor pilotDark;
    QColor pilotGlint;
    QColor rockerRim;
    QColor rockerOn;
    QColor rockerOff;
    QColor rockerShadow;
    QColor rockerEdge;
    QColor rockerText;
    QColor rockerFocus;
    QColor lcdFrame;
    QColor lcdRim;
    QColor lcdSurface;
    QColor lcdTrack;
    QColor lcdText;
    QColor lcdLabel;
    QColor lcdReference;
    QColor lcdCeiling;
    QColor ventRecess;
    QColor ventEdge;
    QColor fanBlade;
    QColor fanRim;
    QColor fanGuard;
    QColor fanHub;
    qreal plugRadius = 8;
    qreal socketRadius = 10;
    qreal bootLength = 17;
    qreal cableShadowWidth = 3;
    qreal cableHighlightWidth = 0.95;
    qreal cableShadowOffset = 2;
    qreal plugMetalWidth = 1.4;
    qreal bootRibWidth = 1;
    qreal cableShadowOpacity = 0.6;
    qreal cableHighlightOpacity = 0.46;
    qreal cableUnselectedOpacity = 0.32;
    qreal plugHighlightOpacity = 0.72;
    qreal plugShadowOpacity = 0.66;
    int gap = 16;
    int railWidth = 28;
    int radius = 3;
    qreal cableWidth = 3.5;
    int hitWidth = 16;
    int titleSize = 16;
    int labelSize = 12;
    int readoutSize = 11;
    MeterStyle meter;
    QFont base;
};
}
