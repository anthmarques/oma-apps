#pragma once

#include <QString>
#include <QStringList>
#include <optional>

namespace oma::services {

struct DesktopEntry {
    QString id;
    QString filePath;
    QString type;
    QString name;
    QString genericName;
    QString comment;
    QString iconName;
    QString execCommand;
    QStringList categories;
    QStringList onlyShowIn;
    QStringList notShowIn;
    bool noDisplay = false;
    bool hidden = false;
    bool isOmarchyWebApp = false;

    bool isUserVisible() const {
        return type == QStringLiteral("Application") && !noDisplay && !hidden && !name.isEmpty()
            && !execCommand.isEmpty();
    }

    bool operator==(const DesktopEntry &) const = default;
};

// Pure parser for freedesktop .desktop files and Omarchy web app launchers.
class DesktopEntryParser {
public:
    static std::optional<DesktopEntry> parseContent(const QString &content, const QString &filePath,
                                                    const QString &desktopId = {}, const QString &locale = {});
    static std::optional<DesktopEntry> parseFile(const QString &filePath, const QString &desktopId = {},
                                                 const QString &locale = {});
    static bool isOmarchyWebAppExec(const QString &execCommand);
};

} // namespace oma::services
