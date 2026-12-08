#include "services/package_catalog_service.h"

#include <QLocale>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>

namespace oma::services {

namespace {

QStringList parsePacmanWordList(const QString &raw) {
    const QString trimmed = raw.trimmed();
    if (trimmed.isEmpty() || trimmed == QStringLiteral("None")) {
        return {};
    }
    return trimmed.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
}

void applyField(domain::InstalledPackage &pkg, const QString &key, const QString &value) {
    if (key == QStringLiteral("Name")) {
        pkg.name = value;
    } else if (key == QStringLiteral("Version")) {
        pkg.version = value;
    } else if (key == QStringLiteral("Description")) {
        pkg.description = value;
    } else if (key == QStringLiteral("URL")) {
        pkg.url = (value == QStringLiteral("None")) ? QString() : value;
    } else if (key == QStringLiteral("Installed Size")) {
        pkg.installedBytes = PackageCatalogService::parseSizeBytes(value);
    } else if (key == QStringLiteral("Install Date")) {
        pkg.installDate = PackageCatalogService::parseInstallDate(value);
    } else if (key == QStringLiteral("Install Reason")) {
        pkg.installReason = value.startsWith(QStringLiteral("Explicitly"), Qt::CaseInsensitive)
            ? domain::InstallReason::Explicit
            : domain::InstallReason::Dependency;
    } else if (key == QStringLiteral("Required By")) {
        pkg.requiredBy = parsePacmanWordList(value);
    } else if (key == QStringLiteral("Optional For")) {
        pkg.optionalFor = parsePacmanWordList(value);
    }
}

} // namespace

PackageCatalogService::PackageCatalogService(infra::IProcessRunner &runner) : runner_(runner) {}

qint64 PackageCatalogService::parseSizeBytes(const QString &sizeText) {
    static const QRegularExpression re(QStringLiteral("^\\s*([0-9]+(?:\\.[0-9]+)?)\\s*(B|KiB|MiB|GiB|TiB|KB|MB|GB|TB)\\s*$"));
    const QRegularExpressionMatch match = re.match(sizeText);
    if (!match.hasMatch()) {
        return 0;
    }
    const double number = match.captured(1).toDouble();
    const QString unit = match.captured(2);
    double multiplier = 1.0;
    if (unit == QStringLiteral("KiB")) {
        multiplier = 1024.0;
    } else if (unit == QStringLiteral("MiB")) {
        multiplier = 1024.0 * 1024.0;
    } else if (unit == QStringLiteral("GiB")) {
        multiplier = 1024.0 * 1024.0 * 1024.0;
    } else if (unit == QStringLiteral("TiB")) {
        multiplier = 1024.0 * 1024.0 * 1024.0 * 1024.0;
    } else if (unit == QStringLiteral("KB")) {
        multiplier = 1000.0;
    } else if (unit == QStringLiteral("MB")) {
        multiplier = 1000.0 * 1000.0;
    } else if (unit == QStringLiteral("GB")) {
        multiplier = 1000.0 * 1000.0 * 1000.0;
    } else if (unit == QStringLiteral("TB")) {
        multiplier = 1000.0 * 1000.0 * 1000.0 * 1000.0;
    }
    return static_cast<qint64>(std::llround(number * multiplier));
}

QDateTime PackageCatalogService::parseInstallDate(const QString &dateText) {
    // Under LC_ALL=C, pacman prints dates like "Thu Nov  5 04:44:39 2026" or
    // "Thu Nov 15 04:44:39 2026". Normalize repeated spaces first.
    QString normalized = dateText.simplified();
    if (normalized.isEmpty()) {
        return {};
    }
    const QLocale cLocale = QLocale::c();
    QDateTime dt = cLocale.toDateTime(normalized, QStringLiteral("ddd MMM d HH:mm:ss yyyy"));
    if (dt.isValid()) {
        return dt;
    }
    // Fallback for ISO-8601 timestamps if ever encountered.
    return QDateTime::fromString(normalized, Qt::ISODate);
}

QVector<domain::InstalledPackage> PackageCatalogService::parsePacmanQi(const QString &output) {
    QVector<domain::InstalledPackage> packages;
    domain::InstalledPackage current;
    bool hasPackage = false;
    QString currentKey;
    QString currentValue;

    auto flushField = [&]() {
        if (!currentKey.isEmpty()) {
            applyField(current, currentKey, currentValue.trimmed());
            currentKey.clear();
            currentValue.clear();
        }
    };

    auto flushPackage = [&]() {
        flushField();
        if (hasPackage && !current.name.isEmpty()) {
            packages.push_back(std::move(current));
        }
        current = domain::InstalledPackage{};
        hasPackage = false;
    };

    const QStringList lines = output.split(QLatin1Char('\n'));
    for (QString line : lines) {
        if (line.endsWith(QLatin1Char('\r'))) {
            line.chop(1);
        }
        if (line.trimmed().isEmpty()) {
            flushPackage();
            continue;
        }
        // Continuation lines in `pacman -Qi` are indented with leading spaces.
        if (line.startsWith(QLatin1Char(' ')) || line.startsWith(QLatin1Char('\t'))) {
            if (!currentKey.isEmpty()) {
                if (!currentValue.isEmpty()) {
                    currentValue += QLatin1Char(' ');
                }
                currentValue += line.trimmed();
            }
            continue;
        }

        const qsizetype colon = line.indexOf(QStringLiteral(" : "));
        if (colon < 0) {
            continue;
        }
        flushField();
        currentKey = line.left(colon).trimmed();
        currentValue = line.mid(colon + 3).trimmed();
        hasPackage = true;
    }
    flushPackage();

    return packages;
}

QSet<QString> PackageCatalogService::parseNameList(const QString &output) {
    QSet<QString> names;
    for (const QString &line : output.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        const QString trimmed = line.trimmed();
        if (!trimmed.isEmpty()) {
            names.insert(trimmed);
        }
    }
    return names;
}

QHash<QString, QString> PackageCatalogService::parseFileOwners(const QString &output) {
    // Format under LC_ALL=C: "<path> is owned by <package> <version>"
    static const QRegularExpression re(QStringLiteral("^(.+) is owned by (\\S+) \\S+$"));
    QHash<QString, QString> owners;
    for (QString line : output.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        if (line.endsWith(QLatin1Char('\r'))) {
            line.chop(1);
        }
        const QRegularExpressionMatch match = re.match(line);
        if (match.hasMatch()) {
            owners.insert(match.captured(1), match.captured(2));
        }
    }
    return owners;
}

PackageCatalogResult PackageCatalogService::loadInstalledPackages() const {
    PackageCatalogResult result;

    const infra::ProcessOutput qiOut = runner_.run({
        .program = QStringLiteral("pacman"),
        .arguments = {QStringLiteral("-Qi")},
    });
    if (!qiOut.started) {
        result.error = qiOut.spawnError.isEmpty() ? QStringLiteral("Failed to start pacman") : qiOut.spawnError;
        return result;
    }
    if (qiOut.timedOut) {
        result.error = QStringLiteral("Timed out while querying installed packages from pacman");
        return result;
    }
    if (qiOut.exitCode != 0) {
        result.error = qiOut.standardError.trimmed().isEmpty()
            ? QStringLiteral("pacman -Qi exited with code %1").arg(qiOut.exitCode)
            : qiOut.standardError.trimmed();
        return result;
    }

    QVector<domain::InstalledPackage> packages = parsePacmanQi(qiOut.standardOutput);

    // Foreign (AUR / local) packages: exit code 1 with empty stdout means none installed.
    const infra::ProcessOutput foreignOut = runner_.run({
        .program = QStringLiteral("pacman"),
        .arguments = {QStringLiteral("-Qqm")},
    });
    const QSet<QString> foreignSet = (foreignOut.started && foreignOut.exitCode == 0)
        ? parseNameList(foreignOut.standardOutput)
        : QSet<QString>{};

    // Orphan packages: exit code 1 with empty stdout means none installed.
    const infra::ProcessOutput orphanOut = runner_.run({
        .program = QStringLiteral("pacman"),
        .arguments = {QStringLiteral("-Qdtq")},
    });
    const QSet<QString> orphanSet = (orphanOut.started && orphanOut.exitCode == 0)
        ? parseNameList(orphanOut.standardOutput)
        : QSet<QString>{};

    for (auto &pkg : packages) {
        if (foreignSet.contains(pkg.name)) {
            pkg.repository = domain::PackageRepoKind::Aur;
        }
        if (orphanSet.contains(pkg.name)) {
            pkg.isOrphan = true;
        }
    }

    std::sort(packages.begin(), packages.end(),
              [](const domain::InstalledPackage &a, const domain::InstalledPackage &b) {
                  return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
              });

    result.packages = std::move(packages);
    return result;
}

QHash<QString, QString> PackageCatalogService::resolveFileOwners(const QStringList &filePaths) const {
    if (filePaths.isEmpty()) {
        return {};
    }

    QHash<QString, QString> owners;
    constexpr qsizetype batchSize = 200;
    for (qsizetype offset = 0; offset < filePaths.size(); offset += batchSize) {
        QStringList args{QStringLiteral("-Qo")};
        const qsizetype end = std::min(offset + batchSize, filePaths.size());
        for (qsizetype i = offset; i < end; ++i) {
            args.push_back(filePaths[i]);
        }

        const infra::ProcessOutput out = runner_.run({
            .program = QStringLiteral("pacman"),
            .arguments = args,
        });
        // pacman -Qo exits with 1 if *any* requested path is unowned, while still
        // printing every owned path to stdout. Parse stdout whenever it ran.
        if (out.started && !out.timedOut && !out.standardOutput.isEmpty()) {
            const QHash<QString, QString> batchOwners = parseFileOwners(out.standardOutput);
            for (auto it = batchOwners.cbegin(); it != batchOwners.cend(); ++it) {
                owners.insert(it.key(), it.value());
            }
        }
    }

    return owners;
}

} // namespace oma::services
