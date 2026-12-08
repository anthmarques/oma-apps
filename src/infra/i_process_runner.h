#pragma once

#include <QMap>
#include <QString>
#include <QStringList>
#include <functional>

namespace oma::infra {

struct ProcessRequest {
    QString program = {};
    QStringList arguments = {};
    QMap<QString, QString> environment = {};
    bool forceCLocale = true;
    int timeoutMs = 30000;
};

struct ProcessOutput {
    bool started = false;
    bool timedOut = false;
    int exitCode = -1;
    QString standardOutput = {};
    QString standardError = {};
    QString spawnError = {};
};

// Abstract boundary for running external OS commands.
// Services depend on this interface so tests can inject deterministic fakes
// without touching the host system.
class IProcessRunner {
public:
    using OutputCallback = std::function<void(const QString &)>;

    virtual ~IProcessRunner() = default;

    virtual ProcessOutput run(const ProcessRequest &request, OutputCallback onChunk = nullptr) = 0;
    virtual bool commandExists(const QString &program) const = 0;
};

} // namespace oma::infra
