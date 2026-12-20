// SPDX-License-Identifier: AGPL-3.0-only
#include "WindowShowCounter.hpp"
#include <QScreen>
#include <QWindow>

static int rackSettingsCheck(QApplication &app, HostI18n &host, GlobalSettingsDialog &global,
                             const QString &path)
{
    using Mode = ApplicationSettings::RackFanMode;
    auto &settings = ApplicationSettings::instance();
    QString error;
    WindowShowCounter counter;
    app.installEventFilter(&counter);
    check(host.manager().setLanguage("zh-CN", &error), "Chinese rack settings");
    global.resize(global.width(), global.sizeHint().height());
    global.move(global.screen()->availableGeometry().topLeft() + QPoint(24, 18));
    global.show();
    global.raise();
    global.activateWindow();
    auto *mode = global.findChild<QComboBox *>("application.rackFanMode");
    auto *seconds = global.findChild<QDoubleSpinBox *>("application.rackFanWindowSeconds");
    auto *speed = global.findChild<QSpinBox *>("application.rackFanSpeedPercent");
    check(mode && seconds && speed && mode->count() == 3, "three translated fan modes");
    check(mode->currentData().toInt() == int(Mode::signal) && seconds->isEnabled() &&
              seconds->value() == 2.0 && seconds->singleStep() == 0.1 && seconds->minimum() == 0.1 &&
              seconds->maximum() == 30 && speed->value() == 50 && !speed->isVisible(),
          "default signal window and independent fixed speed");
    QDir output(path);
    check(output.mkpath("."), "settings capture path");
    auto capture = [&](const QString &name) {
        QEventLoop settle;
        QTimer::singleShot(110, &settle, &QEventLoop::quit);
        settle.exec();
        check(global.isVisible() && global.windowHandle()->isExposed() &&
                  IsWindowVisible(reinterpret_cast<HWND>(global.winId())) &&
                  global.screen()->geometry().contains(global.geometry()),
              "real global settings client visible on screen");
        const auto image = global.screen()->grabWindow(global.winId());
        check(!image.isNull() && image.save(output.filePath(name + ".png")),
              "capture the actual settings window");
        const auto pixels = image.toImage();
        int labels = 0;
        for (auto *group : global.findChildren<QGroupBox *>())
        {
            if (!group->isVisible())
                continue;
            auto pixel = [&](QWidget *item, QPoint point) {
                return pixels.pixelColor(item->mapTo(&global, point) * global.devicePixelRatioF());
            };
            const auto panel = pixel(group, {5, 25});
            check(pixel(group, {12, 4}) == panel, "no window-colored patch behind group title");
            for (auto *label : group->findChildren<QLabel *>())
                if (label->isVisible())
                {
                    check(pixel(label, {1, 1}) == panel, "field labels share their parent panel surface");
                    ++labels;
                }
        }
        check(labels >= 10, "application, meter and rack labels visible");
        std::printf("CAPTURE %s %dx%d\n", name.toUtf8().constData(), image.width(), image.height());
    };
    auto *appearance = global.findChild<QComboBox *>("application.rackAppearance");
    using Appearance = ApplicationSettings::RackAppearance;
    check(appearance && appearance->isVisible() && appearance->count() == 2 &&
              settings.rackAppearance() == Appearance::hardware && appearance->currentText() == "拟物",
          "rack hardware by default");
    check(Controls::appearance(&global) == Controls::Appearance::digital,
          "rack setting leaves global dialog controls digital");
    capture("67-fan-window");
    seconds->setValue(3.7);
    mode->setCurrentIndex(mode->findData(int(Mode::stationary)));
    check(settings.rackFanMode() == Mode::stationary && !seconds->isEnabled() && !speed->isVisible(),
          "stationary mode");
    mode->setCurrentIndex(mode->findData(int(Mode::constant)));
    check(speed->isVisible() && !seconds->isVisible() && speed->minimum() == 1 && speed->maximum() == 100,
          "fixed speed displayed instead of the signal window");
    speed->setValue(73);
    check(settings.rackFanSpeedPercent() == 73 && settings.rackFanWindowSeconds() == 3.7,
          "fixed and signal values independent");
    capture("68-fixed-speed");
    appearance->setCurrentIndex(appearance->findData(int(Appearance::digital)));
    check(settings.rackAppearance() == Appearance::digital && !mode->isEnabled() && !speed->isEnabled() &&
              speed->value() == 73,
          "digital hides physical decoration and preserves speed");
    capture("88-flat-settings");
    QSet<QString> styles;
    QSet<QString> labels;
    for (const auto &locale : {"zh-CN", "ja-JP", "en-US", "ko-KR"})
    {
        check(host.manager().setLanguage(locale, &error), "settings locale");
        app.processEvents();
        check(mode->currentData().toInt() == int(Mode::constant) && speed->value() == 73 &&
                  mode->currentText() == hostText("settings.fanConstant", "missing"),
              "translated controls retain stored values");
        check(mode->width() >=
                  mode->fontMetrics().horizontalAdvance(mode->currentText()) + Controls::sidebarControlHeight,
              "localized fan caption fits");
        check(appearance->currentText() == hostText("settings.rackDigital", "missing") &&
                  appearance->currentData().toInt() == int(Appearance::digital) &&
                  appearance->itemText(0) == hostText("settings.rackHardware", "missing"),
              "appearance catalogues and current selection");
        styles.insert(appearance->currentText());
        labels.insert(mode->currentText());
    }
    check(labels.size() == 4, "four localized constant speed labels");
    QSettings saved(QSettings::defaultFormat(), QSettings::UserScope, "WinJACKNexus", "Application");
    check(saved.value("rackFanSpeedPercent").toInt() == 73 &&
              saved.value("rackFanWindowSeconds").toDouble() == 3.7 &&
              saved.value("rackFanMode").toInt() == int(Mode::constant),
          "three isolated INI keys");
    check(styles.size() == 4 && saved.value("rackAppearance").toString() == "digital",
          "appearance persisted");
    settings.setRackAppearance(Appearance::hardware);
    check(mode->isEnabled() && speed->isEnabled() && saved.value("rackAppearance").toString() == "hardware",
          "settings notification reactivates saved fan controls");
    settings.setRackFanMode(Mode::signal);
    check(seconds->isVisible() && seconds->isEnabled() && seconds->value() == 3.7,
          "settings notification restores the selected signal window");
    settings.setRackFanWindowSeconds(1.24);
    check(seconds->value() == 1.2, "one decimal precision");
    settings.setRackFanWindowSeconds(31.0);
    settings.setRackFanSpeedPercent(0);
    check(seconds->value() == 30.0 && speed->value() == 1, "input ranges enforced by public API");
    check(counter.shows <= 100, "global settings window budget");
    std::printf("PASS rack fan settings checks=%d top-level shows=%d\n", assertions, counter.shows);
    return 0;
}

static int rackSoundSettingsCheck(QApplication &app, HostI18n &host, GlobalSettingsDialog &global,
                                  const QString &path)
{
    WindowShowCounter counter;
    app.installEventFilter(&counter);
    auto &settings = ApplicationSettings::instance();
    QString error;
    check(host.manager().setLanguage("zh-CN", &error), "Chinese sound settings");
    global.resize(global.width(), global.sizeHint().height());
    global.move(global.screen()->availableGeometry().topLeft() + QPoint(24, 18));
    global.show();
    global.raise();
    global.activateWindow();
    auto *enabled = global.findChild<QCheckBox *>("application.rackSoundsEnabled");
    auto *device = global.findChild<QComboBox *>("application.rackSoundDevice");
    check(enabled && device && !enabled->isChecked() && !settings.rackSoundsEnabled() &&
              !device->isEnabled() && device->currentIndex() == 0 && settings.rackSoundDevice().isEmpty(),
          "sounds opt in, default Windows device");
    const auto available = WinJACKNexus::UI::rackSoundOutputs();
    check(device->count() == available.size() + 1, "Windows render endpoints and a default choice");
    QSet<QString> labels;
    for (const auto &locale : {"en-US", "ja-JP", "ko-KR", "zh-CN"})
    {
        check(host.manager().setLanguage(locale, &error), "sound settings language");
        check(enabled->text() == hostText("settings.rackSounds", "missing") &&
                  enabled->toolTip().contains("sfx") &&
                  device->currentText() == hostText("settings.rackOutputDefault", "missing"),
              "translated action, path and Windows label");
        labels.insert(enabled->text());
    }
    check(labels.size() == 4, "four localized switch labels");
    enabled->click();
    check(device->isEnabled() && settings.rackSoundsEnabled(), "playback device becomes available");
    QSettings saved(QSettings::defaultFormat(), QSettings::UserScope, "WinJACKNexus", "Application");
    if (!available.isEmpty())
    {
        device->setCurrentIndex(1);
        check(saved.value("rackSoundsEnabled").toBool() &&
                  saved.value("rackSoundDevice").toString() == available.front().id &&
                  device->currentText() == available.front().name,
              "render endpoint ID persisted");
    }
    settings.setRackSoundDevice("absent-test-endpoint");
    check(device->currentText() == hostText("settings.rackOutputMissing", "missing") &&
              device->currentData() == "absent-test-endpoint",
          "offline choice stays selected");
    device->setCurrentIndex(0);
    check(saved.value("rackSoundDevice").toString().isEmpty(), "Windows default persisted");
    QEventLoop settle;
    QTimer::singleShot(180, &settle, &QEventLoop::quit);
    settle.exec();
    check(global.windowHandle()->isExposed() && IsWindowVisible(reinterpret_cast<HWND>(global.winId())) &&
              global.screen()->geometry().contains(global.geometry()) && enabled->isVisible() &&
              device->isVisible() &&
              device->width() > device->fontMetrics().horizontalAdvance(device->currentText()),
          "sound controls visible in real global settings");
    QDir output(path);
    check(output.mkpath(".") &&
              global.screen()->grabWindow(global.winId()).save(output.filePath("83-sound-settings.png")),
          "capture real sound settings");
    enabled->click();
    check(!saved.value("rackSoundsEnabled").toBool() && !device->isEnabled(),
          "disable sound without changing the output");
    check(counter.shows <= 100, "sound settings window budget");
    std::printf("PASS rack sound settings endpoints=%d checks=%d top-level shows=%d\n", int(available.size()),
                assertions, counter.shows);
    return 0;
}

static int csvDirectoryCheck(QApplication &app, HostI18n &host, GlobalSettingsDialog &global,
                             const QString &path, const QString &customRoot)
{
    WindowShowCounter counter;
    app.installEventFilter(&counter);
    global.resize(global.width(), global.sizeHint().height());
    global.move(global.screen()->availableGeometry().topLeft() + QPoint(24, 18));
    global.show();
    global.raise();
    global.activateWindow();
    auto *root = global.findChild<QLineEdit *>("application.csvLogRoot");
    auto *reset = global.findChild<QPushButton *>("application.resetCsvRoot");
    check(root && reset && root->isReadOnly() && root->text() == customRoot,
          "existing custom CSV folder displayed");
    QSet<QString> captions;
    for (const auto &locale : {"en-US", "ja-JP", "ko-KR", "zh-CN"})
    {
        QString error;
        check(host.manager().setLanguage(locale, &error), "CSV settings language");
        check(reset->text() == hostText("settings.resetCsvRoot", "missing") &&
                  reset->toolTip().contains("lufs_log") && root->text() == customRoot,
              "translated CSV action preserves the chosen folder");
        captions.insert(reset->text());
    }
    check(captions.size() == 4 && reset->text() == QStringLiteral("恢复默认"), "four localized captions");
    reset->click();
    const auto expected = QDir(QCoreApplication::applicationDirPath()).filePath("lufs_log");
    QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, "WinJACKNexus", "Meterbridge");
    check(!settings.contains("logRootDirectory") && root->text() == expected,
          "restoring the default removes the saved override");
    QEventLoop settle;
    QTimer::singleShot(150, &settle, &QEventLoop::quit);
    settle.exec();
    check(global.windowHandle()->isExposed() && IsWindowVisible(reinterpret_cast<HWND>(global.winId())) &&
              global.screen()->geometry().contains(global.geometry()) && reset->isVisible(),
          "CSV root visible in the real settings window");
    QDir output(path);
    check(output.mkpath(".") &&
              global.screen()->grabWindow(global.winId()).save(output.filePath("77-csv.png")),
          "capture real CSV settings");
    check(counter.shows <= 100, "CSV settings window budget");
    std::printf("PASS CSV directory %s checks=%d top-level shows=%d\n", expected.toUtf8().constData(),
                assertions, counter.shows);
    return 0;
}
