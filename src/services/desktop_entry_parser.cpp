#include "services/desktop_entry_parser.h"

#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>

namespace oma::services {

namespace {

QStringList splitSemicolonList(const QString &value) {
    QStringList items;
    for (const QString &part : value.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
        const QString trimmed = part.trimmed();
        if (!trimmed.isEmpty()) {
            items << trimmed;
        }
    }
    return items;
}

bool parseBool(const QString &value) {
    return value.trimmed().compare(QStringLiteral("true"), Qt::CaseInsensitive) == 0;
}

QString unescapeDesktopValue(const QString &raw) {
    QString out;
    out.reserve(raw.size());
    for (qsizetype i = 0; i < raw.size(); ++i) {
        if (raw[i] == QLatin1Char('\\') && i + 1 < raw.size()) {
            const QChar next = raw[++i];
            switch (next.unicode()) {
            case 's':
                out += QLatin1Char(' ');
                break;
            case 'n':
                out += QLatin1Char('\n');
                break;
            case 't':
                out += QLatin1Char('\t');
                break;
            case 'r':
                out += QLatin1Char('\r');
                break;
            case '\\':
                out += QLatin1Char('\\');
                break;
            default:
                out += QLatin1Char('\\');
                out += next;
                break;
            }
        } else {
            out += raw[i];
        }
    }
    return out;
}

QString pickLocalized(const QHash<QString, QString> &values, const QString &baseKey, const QString &locale) {
    if (!locale.isEmpty()) {
        // Normalize BCP-47 hyphen tags (pt-BR) to XDG underscore tags (pt_BR).
        QString normalized = locale;
        normalized.replace(QLatin1Char('-'), QLatin1Char('_'));
        if (const auto it = values.constFind(baseKey + QLatin1Char('[') + normalized + QLatin1Char(']'));
            it != values.constEnd()) {
            return it.value();
        }
        if (const qsizetype sep = normalized.indexOf(QLatin1Char('_')); sep > 0) {
            const QString lang = normalized.left(sep);
            if (const auto it = values.constFind(baseKey + QLatin1Char('[') + lang + QLatin1Char(']'));
                it != values.constEnd()) {
                return it.value();
            }
        }
    }
    return values.value(baseKey);
}

} // namespace

bool DesktopEntryParser::isOmarchyWebAppExec(const QString &execCommand) {
    return execCommand.contains(QStringLiteral("omarchy-launch-webapp"))
        || execCommand.contains(QStringLiteral("omarchy-webapp-handler"));
}

std::optional<DesktopEntry> DesktopEntryParser::parseContent(const QString &content, const QString &filePath,
                                                             const QString &desktopId, const QString &locale) {
    bool inDesktopEntry = false;
    bool foundDesktopEntry = false;
    QHash<QString, QString> fields;

    const QStringList lines = content.split(QLatin1Char('\n'));
    for (QString line : lines) {
        if (line.endsWith(QLatin1Char('\r'))) {
            line.chop(1);
        }
        const QString trimmed = line.trimmed();
        if (trimmed.isEmpty() || trimmed.startsWith(QLatin1Char('#'))) {
            continue;
        }
        if (trimmed.startsWith(QLatin1Char('[')) && trimmed.endsWith(QLatin1Char(']'))) {
            inDesktopEntry = (trimmed == QStringLiteral("[Desktop Entry]"));
            if (inDesktopEntry) {
                foundDesktopEntry = true;
            }
            continue;
        }
        if (!inDesktopEntry) {
            continue;
        }

        const qsizetype eq = trimmed.indexOf(QLatin1Char('='));
        if (eq <= 0) {
            continue;
        }
        const QString key = trimmed.left(eq).trimmed();
        const QString value = unescapeDesktopValue(trimmed.mid(eq + 1).trimmed());
        fields.insert(key, value);
    }

    if (!foundDesktopEntry) {
        return std::nullopt;
    }

    DesktopEntry entry;
    entry.id = desktopId.isEmpty() ? QFileInfo(filePath).completeBaseName() : desktopId;
    entry.filePath = filePath;
    entry.type = fields.value(QStringLiteral("Type"));
    entry.name = pickLocalized(fields, QStringLiteral("Name"), locale);
    entry.genericName = pickLocalized(fields, QStringLiteral("GenericName"), locale);
    entry.comment = pickLocalized(fields, QStringLiteral("Comment"), locale);
    entry.iconName = fields.value(QStringLiteral("Icon"));
    entry.execCommand = fields.value(QStringLiteral("Exec"));
    entry.categories = splitSemicolonList(fields.value(QStringLiteral("Categories")));
    entry.onlyShowIn = splitSemicolonList(fields.value(QStringLiteral("OnlyShowIn")));
    entry.notShowIn = splitSemicolonList(fields.value(QStringLiteral("NotShowIn")));
    entry.noDisplay = parseBool(fields.value(QStringLiteral("NoDisplay")));
    entry.hidden = parseBool(fields.value(QStringLiteral("Hidden")));
    entry.isOmarchyWebApp = isOmarchyWebAppExec(entry.execCommand);

    return entry;
}

std::optional<DesktopEntry> DesktopEntryParser::parseFile(const QString &filePath, const QString &desktopId,
                                                          const QString &locale) {
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        return std::nullopt;
    }
    return parseContent(QString::fromUtf8(file.readAll()), filePath, desktopId, locale);
}

} // namespace oma::services
