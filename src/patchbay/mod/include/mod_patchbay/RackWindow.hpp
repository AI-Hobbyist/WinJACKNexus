// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <mod_patchbay/RackSession.hpp>
#include <WinJACKNexus/UI/AnimatedWidget.hpp>
#include <memory>

namespace WinJACKNexus::Patchbay::Rack
{
// An editor on the existing graph. Windows own only their presentation state.
class MOD_PATCHBAY_API RackWindow final : public UI::AnimatedWidget
{
  public:
    RackWindow(Session *session, const Id &context, QWidget *owner = nullptr);
    ~RackWindow() override;
    const Id &target() const;
    void setRear(bool enabled);
    bool rear() const;
    bool reveal(const Endpoint &endpoint);
    std::optional<QPoint> socketCenter(const Endpoint &endpoint) const;

  protected:
    void paintContent(QPainter &) override;
    void advanceFrame() override;
    void resizeEvent(QResizeEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void contextMenuEvent(QContextMenuEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    bool event(QEvent *) override;
    bool eventFilter(QObject *, QEvent *) override;

  private:
    RackWindow(Session *session, const Id &context, const Id &device);
    struct Impl;
    std::unique_ptr<Impl> d;
};
}
