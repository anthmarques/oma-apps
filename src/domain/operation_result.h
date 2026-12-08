#pragma once

#include <QString>

namespace oma::domain {

enum class OperationStatus {
    Succeeded,
    Cancelled,
    Failed,
};

struct OperationResult {
    OperationStatus status = OperationStatus::Failed;
    int exitCode = -1;
    QString errorSummary = {};
    QString outputLog = {};
    bool requiresTerminalFallback = false;

    bool succeeded() const { return status == OperationStatus::Succeeded; }
    bool operator==(const OperationResult &) const = default;
};

} // namespace oma::domain
