// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <QLineF>
#include <QPainterPath>
#include <QPolygonF>
#include <QPointF>
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace WinJACKNexus::Patchbay::Rack
{
// Everything in this class lives on the GUI thread. Points are in logical
// viewport pixels. The plugs are pinned, the rest of the lead can swing.
class Cable
{
  public:
    static constexpr int links = 24;
    using Points = std::array<QPointF, links + 1>;

    void attach(QPointF a, QPointF b, QPointF exitA, QPointF exitB, int lane, int hitWidth,
                qreal floor = std::numeric_limits<qreal>::max(), bool animateArrival = true)
    {
        const auto delta = b - a;
        const qreal dx = std::abs(delta.x());
        const qreal dy = std::abs(delta.y());
        const qreal horizontal = dx / (dx + 1.3 * dy + 1);
        const qreal slack = 34 + lane * 9 + std::min(355.0, dx * 0.34) * horizontal * horizontal;
        const qreal drop = std::min(slack, std::max(19.0, floor - std::max(a.y(), b.y()) - 13));
        if (ready_ && drop == drop_ && a == a_ && b == b_ && exitA == exitA_ && exitB == exitB_ &&
            hitWidth == hitWidth_ && lane == lane_)
            return;
        const QPointF da = a - a_, db = b - b_;
        if (ready_ && drop == drop_ && da == db && exitA == exitA_ && exitB == exitB_ && lane == lane_ &&
            hitWidth == hitWidth_)
        {
            // Panning an entire cabinet should not excite the simulation.
            for (auto *set : {&current_, &previous_, &rest_})
                for (auto &point : *set)
                    point += da;
            path_.translate(da);
            polyline_.translate(da);
            a_ = a;
            b_ = b;
            return;
        }
        a_ = a;
        b_ = b;
        exitA_ = exitA;
        exitB_ = exitB;
        lane_ = lane;
        hitWidth_ = hitWidth;
        drop_ = drop;

        // With nearly vertical leads a single Bezier can reverse direction at
        // a cusp. Join two arms at a shared, horizontal tangent, and leave
        // room for the return arm on the side of the lower connector.
        const bool reverse = a.y() > b.y();
        const auto high = reverse ? b : a;
        const auto low = reverse ? a : b;
        const auto highDirection = reverse ? exitB : exitA;
        const auto lowDirection = reverse ? exitA : exitB;
        const auto span = length(delta);
        const auto side = low.x() < high.x() ? -1.0 : 1.0;
        const auto radius = std::min(61.0, 30 + span * 0.065);
        const auto lowerWidth = std::max(radius, dx * (0.29 + 0.21 * horizontal));
        const auto upperWidth = std::max(radius, dx - lowerWidth);
        const QPointF trough(low.x() - side * lowerWidth, low.y() + drop);
        const auto upperTangent = high + highDirection * std::min(0.66 * (dy + drop), 0.50 * span + 18);
        const auto lowerTangent = low + lowDirection * (drop * 0.58);
        const auto arrive = trough - QPointF(upperWidth * 0.62 * side, 0);
        const auto leave = trough + QPointF(lowerWidth * 0.58 * side, 0);
        const auto cubic = [](QPointF p, QPointF c1, QPointF c2, QPointF q, qreal t) {
            const auto u = 1 - t;
            return p * (u * u * u) + c1 * (3 * u * u * t) + c2 * (3 * u * t * t) + q * (t * t * t);
        };
        std::array<QPointF, links * 3 + 1> sampled;
        std::array<qreal, links * 3 + 1> arc{};
        sampled[0] = a;
        for (int j = 1; j <= links * 3; ++j)
        {
            const qreal t = (reverse ? 3 * links - j : j) / (1.5 * links);
            sampled[j] = t <= 1 ? cubic(high, upperTangent, arrive, trough, t)
                                : cubic(trough, leave, lowerTangent, low, t - 1);
            arc[j] = arc[j - 1] + length(sampled[j] - sampled[j - 1]);
        }
        linkLength_ = std::max(0.5, arc.back() / links);
        int next = 1;
        for (int i = 1; i < links; ++i)
        {
            const auto distance = i * linkLength_;
            while (next < links * 3 && arc[next] < distance)
                ++next;
            const auto mix = std::clamp(
                (distance - arc[next - 1]) / std::max(0.0001, arc[next] - arc[next - 1]), 0.0, 1.0);
            rest_[i] = sampled[next - 1] * (1.0 - mix) + sampled[next] * mix;
        }
        rest_.front() = a;
        rest_.back() = b;
        if (!ready_ || std::max(length(da), length(db)) > std::max(90.0, span * 0.45))
            current_ = previous_ = rest_;
        else
        {
            // Keep part of the old momentum when the user moves an end.
            for (int j = 1; j < links; ++j)
            {
                const qreal t = qreal(j) / links;
                const auto displacement = da * std::pow(1 - t, 4) + db * std::pow(t, 4);
                current_[j] += displacement;
                previous_[j] += displacement;
            }
            current_.front() = previous_.front() = a;
            current_.back() = previous_.back() = b;
        }
        // An already wired cabinet opens at its analytical equilibrium. Only
        // a new connection or movement of a terminal should set it swinging.
        quiet_ = ready_ || animateArrival ? 0.0 : 0.10;
        ready_ = true;
        rebuild();
    }

    bool advance(double dt)
    {
        if (!moving() || dt <= 0)
            return false;
        // Substeps constrain numerical error only. Redraws follow the shared
        // application frame clock, including 30 and 120 FPS.
        dt = std::min(dt, 0.05);
        const int steps = std::max(1, int(std::ceil(dt * 120)));
        const double h = dt / steps;
        const auto before = current_;
        for (int n = 0; n < steps; ++n)
        {
            const auto damping = std::exp(-7.0 * h) * std::clamp(h / previousStep_, 0.25, 2.0);
            previousStep_ = h;
            for (int j = 1; j < links; ++j)
            {
                const auto old = current_[j];
                const auto velocity = (old - previous_[j]) * damping;
                const auto acceleration = QPointF(0, 840) + (rest_[j] - old) * 61.0;
                current_[j] = old + velocity + acceleration * (h * h);
                previous_[j] = old;
            }
            for (int sweep = 0; sweep < 5; ++sweep)
            {
                for (int i = 0; i < links; ++i)
                {
                    const int j = (sweep & 1) ? links - 1 - i : i;
                    const auto delta = current_[j + 1] - current_[j];
                    const auto correction = delta * (1 - linkLength_ / std::max(0.0001, length(delta)));
                    if (j)
                        current_[j] += correction * (j == links - 1 ? 1.0 : 0.5);
                    if (j + 1 != links)
                        current_[j + 1] -= correction * (j ? 0.5 : 1.0);
                }
                // Bending stiffness damps small ripples along the sleeve.
                for (int j = 1; j < links; ++j)
                {
                    const auto curvature = current_[j - 1] + current_[j + 1] - 2.0 * current_[j];
                    const auto bias = rest_[j - 1] + rest_[j + 1] - 2.0 * rest_[j];
                    current_[j] += (curvature - bias) * 0.08;
                }
            }
        }
        double speed = 0;
        for (int i = 1; i < links; ++i)
            speed = std::max(speed, length(current_[i] - before[i]) / dt);
        quiet_ = speed < 1.4 ? quiet_ + dt : 0;
        rebuild();
        return true;
    }
    bool moving() const
    {
        return ready_ && quiet_ < 0.10;
    }
    const QPainterPath &path() const
    {
        return path_;
    }
    qreal hitDistanceSquared(QPointF cursor) const
    {
        constexpr auto miss = std::numeric_limits<qreal>::infinity();
        const qreal radius = hitWidth_ * 0.5;
        if (!ready_ || !path_.controlPointRect().adjusted(-radius, -radius, radius, radius).contains(cursor))
            return miss;
        if (polyline_.isEmpty())
            polyline_ = path_.toSubpathPolygons().value(0);
        qreal closest = miss;
        for (qsizetype i = 1; i < polyline_.size(); ++i)
        {
            const auto ab = polyline_.at(i) - polyline_.at(i - 1);
            const auto ac = cursor - polyline_.at(i - 1);
            const auto length2 = QPointF::dotProduct(ab, ab);
            const auto t = length2 > 0 ? std::clamp(QPointF::dotProduct(ac, ab) / length2, 0.0, 1.0) : 0.0;
            const auto delta = ac - t * ab;
            closest = std::min(closest, QPointF::dotProduct(delta, delta));
        }
        return closest <= radius * radius ? closest : miss;
    }
    bool contains(QPointF cursor) const
    {
        return std::isfinite(hitDistanceSquared(cursor));
    }
    static double length(QPointF v)
    {
        return std::hypot(v.x(), v.y());
    }

  private:
    void rebuild()
    {
        polyline_.clear();
        path_.clear();
        path_.moveTo(current_.front());
        for (int i = 0; i < links; ++i)
        {
            const auto first = i ? (current_[i + 1] - current_[i - 1]) / 6.0 : exitA_ * (linkLength_ / 3);
            const auto last =
                i + 1 < links ? (current_[i + 2] - current_[i]) / 6.0 : -exitB_ * (linkLength_ / 3);
            path_.cubicTo(current_[i] + first, current_[i + 1] - last, current_[i + 1]);
        }
    }
    bool ready_{};
    int lane_{};
    int hitWidth_{};
    QPointF a_, b_, exitA_, exitB_;
    Points current_, previous_, rest_;
    qreal drop_{};
    double linkLength_{};
    double previousStep_ = 1.0 / 120;
    double quiet_{};
    QPainterPath path_;
    mutable QPolygonF polyline_;
};
}
