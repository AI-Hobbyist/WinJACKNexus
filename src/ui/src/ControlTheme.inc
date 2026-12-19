// SPDX-License-Identifier: AGPL-3.0-only
// The controls are available before individual Node and Native Fx modules load.
// Register them with the same schema and validation, leaving the v1 table frozen.
struct ControlTheme
{
    ThemeNamespaceRegistry::Lease lease;
    QString error;
    QSharedPointer<const ThemeNamespaceDescriptor> descriptor;

    explicit ControlTheme(ThemeNamespaceRegistry &registry)
    {
        const QString prefix = QStringLiteral("--wjn-theme-controls-");
        const QString id = QStringLiteral("winjacknexus-controls");
        QJsonArray tokens;
        const auto append = [&](const char *name, const char *type, const char *value,
                                const char *description) {
            tokens.append(QJsonObject{{"name", prefix + QLatin1StringView(name)},
                                      {"type", type},
                                      {"default", value},
                                      {"description", description}});
        };
#define WJN_CONTROL_COLOR(member, name, value, desc) append(name, "color", value, desc);
#define WJN_CONTROL_POSITION(member, name, value, desc) append(name, "position", value, desc);
#define WJN_CONTROL_OPACITY(member, name, value, desc) append(name, "opacity", value, desc);
#include "ControlMaterial.inc"
#undef WJN_CONTROL_COLOR
#undef WJN_CONTROL_POSITION
#undef WJN_CONTROL_OPACITY
        const QJsonObject definition{{"descriptorVersion", 1},
                                     {"themeApiVersion", 1},
                                     {"moduleId", id},
                                     {"namespace", prefix},
                                     {"displayName", "WinJACKNexus Controls"},
                                     {"tokens", tokens}};
        if (registry.registerInternal(QJsonDocument(definition).toJson(QJsonDocument::Compact), id, &lease,
                                      &error))
            descriptor = registry.descriptor(id);
    }
};

const ControlTheme &controlTheme()
{
    auto &registry = ThemeNamespaceRegistry::instance();
    static const ControlTheme theme(registry);
    return theme;
}
