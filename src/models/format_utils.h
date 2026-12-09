#pragma once

#include <QLocale>
#include <QString>

namespace oma::models {

inline QString formatByteSize(qint64 bytes) {
    if (bytes <= 0) {
        return QStringLiteral("0 B");
    }
    const QLocale locale;
    constexpr double kKiB = 1024.0;
    constexpr double kMiB = kKiB * 1024.0;
    constexpr double kGiB = kMiB * 1024.0;
    if (bytes >= static_cast<qint64>(kGiB)) {
        return locale.toString(static_cast<double>(bytes) / kGiB, 'f', 2) + QStringLiteral(" GiB");
    }
    if (bytes >= static_cast<qint64>(kMiB)) {
        return locale.toString(static_cast<double>(bytes) / kMiB, 'f', 1) + QStringLiteral(" MiB");
    }
    if (bytes >= static_cast<qint64>(kKiB)) {
        return locale.toString(static_cast<double>(bytes) / kKiB, 'f', 1) + QStringLiteral(" KiB");
    }
    return locale.toString(bytes) + QStringLiteral(" B");
}

} // namespace oma::models
