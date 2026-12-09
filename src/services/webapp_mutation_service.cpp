#include "services/webapp_mutation_service.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>

namespace oma::services {

WebAppMutationService::WebAppMutationService(infra::IProcessRunner &runner, QString iconDir, QString oldIconDir)
    : runner_(runner),
      iconDir_(iconDir.isEmpty() ? defaultIconDir() : std::move(iconDir)),
      oldIconDir_(oldIconDir.isEmpty() ? defaultOldIconDir() : std::move(oldIconDir)) {}

QString WebAppMutationService::defaultIconDir() {
    const QString dataDir = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    return QDir(dataDir).filePath(QStringLiteral("icons/hicolor/256x256/apps"));
}

QString WebAppMutationService::defaultOldIconDir() {
    const QString dataDir = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    return QDir(dataDir).filePath(QStringLiteral("applications/icons"));
}

QString WebAppMutationService::slugifyIconName(const QString &name) {
    QString slug = name.toLower();
    slug.replace(QRegularExpression(QStringLiteral("[^a-z0-9]+")), QStringLiteral("-"));
    while (slug.startsWith(QLatin1Char('-'))) {
        slug.remove(0, 1);
    }
    while (slug.endsWith(QLatin1Char('-'))) {
        slug.chop(1);
    }
    return slug;
}

domain::OperationResult WebAppMutationService::removeWebApp(const domain::InstalledApp &app) const {
    if (app.sourceKind != domain::AppSourceKind::OmarchyWebApp) {
        return {
            .status = domain::OperationStatus::Failed,
            .errorSummary = QStringLiteral("Refusing to remove non-webapp desktop entry via WebAppMutationService"),
        };
    }

    if (app.desktopFilePath.isEmpty()) {
        return {
            .status = domain::OperationStatus::Failed,
            .errorSummary = QStringLiteral("Web application launcher path is empty"),
        };
    }

    const QFileInfo desktopInfo(app.desktopFilePath);
    const QString baseName = desktopInfo.completeBaseName();
    const bool safeName = !baseName.isEmpty() && !baseName.contains(QLatin1Char('/'))
        && baseName != QStringLiteral(".") && baseName != QStringLiteral("..");

    // Prefer Omarchy's official removal script when available.
    if (safeName && runner_.commandExists(QStringLiteral("omarchy-webapp-remove"))) {
        QMap<QString, QString> env;
        env.insert(QStringLiteral("OMARCHY_REMOVE_NOTIFY"), QStringLiteral("false"));

        const infra::ProcessOutput out = runner_.run({
            .program = QStringLiteral("omarchy-webapp-remove"),
            .arguments = {baseName},
            .environment = env,
            .forceCLocale = true,
            .timeoutMs = 15000,
        });
        if (!out.started) {
            return {
                .status = domain::OperationStatus::Failed,
                .exitCode = out.exitCode,
                .errorSummary = out.spawnError.isEmpty() ? QStringLiteral("Failed to run omarchy-webapp-remove")
                                                         : out.spawnError,
            };
        }
        if (out.exitCode != 0) {
            const QString err = out.standardError.trimmed();
            return {
                .status = domain::OperationStatus::Failed,
                .exitCode = out.exitCode,
                .errorSummary = err.isEmpty()
                    ? QStringLiteral("omarchy-webapp-remove exited with code %1").arg(out.exitCode)
                    : err,
                .outputLog = out.standardOutput + out.standardError,
            };
        }
        return {
            .status = domain::OperationStatus::Succeeded,
            .exitCode = 0,
            .outputLog = out.standardOutput,
        };
    }

    // Fallback when omarchy-webapp-remove is not installed: delete the launcher
    // and matching icons directly.
    if (!desktopInfo.exists()) {
        return {
            .status = domain::OperationStatus::Failed,
            .errorSummary = QStringLiteral("Launcher file does not exist: %1").arg(app.desktopFilePath),
        };
    }

    if (!QFile::remove(app.desktopFilePath)) {
        return {
            .status = domain::OperationStatus::Failed,
            .errorSummary = QStringLiteral("Failed to remove launcher file: %1").arg(app.desktopFilePath),
        };
    }

    if (safeName) {
        const QString slug = slugifyIconName(baseName);
        if (!slug.isEmpty()) {
            QFile::remove(QDir(iconDir_).filePath(slug + QStringLiteral(".png")));
        }
        QFile::remove(QDir(iconDir_).filePath(baseName + QStringLiteral(".png")));
        QFile::remove(QDir(oldIconDir_).filePath(baseName + QStringLiteral(".png")));
    }

    if (runner_.commandExists(QStringLiteral("update-desktop-database"))) {
        runner_.run({
            .program = QStringLiteral("update-desktop-database"),
            .arguments = {desktopInfo.absolutePath()},
            .timeoutMs = 10000,
        });
    }

    return {
        .status = domain::OperationStatus::Succeeded,
        .exitCode = 0,
        .outputLog = QStringLiteral("Removed web app %1").arg(baseName),
    };
}

} // namespace oma::services
