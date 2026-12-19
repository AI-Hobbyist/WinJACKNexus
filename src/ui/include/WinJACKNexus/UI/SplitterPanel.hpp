// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <WinJACKNexus/Common/SignalSplitter.hpp>
#include <WinJACKNexus/UI/AnimatedWidget.hpp>
#include <WinJACKNexus/UI/RackStyle.hpp>
#include <QElapsedTimer>
#include <functional>
#include <optional>

namespace WinJACKNexus::UI::Controls
{
class WINJACK_UI_API SplitterPanel final : public AnimatedWidget
{
  public:
    using Config = Common::SplitterConfig;
    using Read = std::function<std::optional<Config>()>;
    using Change = std::function<bool(const Config &)>;
    using Meter = std::function<float(int)>;
    using Edges = std::function<QStringList(uint32_t)>;
    SplitterPanel(Read read, Change change, Meter meter, Edges edges, QWidget *parent = nullptr);
    static QString name(bool sum, bool midi = false);
    static QString mode(int channels);
    static bool confirm(QWidget *owner, const Config &before, const Config &after, const Edges &edges);
    static std::optional<Config> configure(QWidget *owner, const Config &current, const Edges &edges);
    static IconActionButton *groupSwitch(QWidget *parent, const RackStyle &style, const Config::Group &group,
                                         std::function<bool(bool)> change);
    static void drawChannel(QPainter &p, const RackStyle &style, const QRect &rect, const QString &name,
                            const MeterBallistics *level, bool readout);

  protected:
    void paintContent(QPainter &) override;
    void advanceFrame() override;
    void resizeEvent(QResizeEvent *) override;

  private:
    void sync();
    void layoutControls();
    void updateStructure();
    void rebuild();
    Read read_;
    Change change_;
    Meter meter_;
    Edges edges_;
    Config config_;
    RackStyle style_;
    ChoiceField *mode_{};
    ChoiceField *count_{};
    IconActionButton *configure_{};
    ScrollBarField *scroll_{};
    std::vector<IconActionButton *> switches_;
    std::vector<MeterBallistics> meters_;
    std::vector<bool> received_;
    std::vector<double> flashes_;
    QElapsedTimer clock_;
    int groupWidth_{};
    bool initialized_{};
};
}
