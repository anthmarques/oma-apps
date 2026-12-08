#include "infra/qt_process_runner.h"

#include <QEventLoop>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QTimer>

namespace oma::infra {

ProcessOutput QtProcessRunner::run(const ProcessRequest &request, OutputCallback onChunk) {
    ProcessOutput result;

    QProcess process;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    if (request.forceCLocale) {
        env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C"));
    }
    for (auto it = request.environment.cbegin(); it != request.environment.cend(); ++it) {
        if (it.value().isNull()) {
            env.remove(it.key());
        } else {
            env.insert(it.key(), it.value());
        }
    }
    process.setProcessEnvironment(env);

    QEventLoop loop;
    bool finished = false;

    QObject::connect(&process, &QProcess::started, &loop, [&]() { result.started = true; });

    QObject::connect(&process, &QProcess::readyReadStandardOutput, &loop, [&]() {
        const QString chunk = QString::fromUtf8(process.readAllStandardOutput());
        result.standardOutput += chunk;
        if (onChunk && !chunk.isEmpty()) {
            onChunk(chunk);
        }
    });

    QObject::connect(&process, &QProcess::readyReadStandardError, &loop, [&]() {
        const QString chunk = QString::fromUtf8(process.readAllStandardError());
        result.standardError += chunk;
        if (onChunk && !chunk.isEmpty()) {
            onChunk(chunk);
        }
    });

    QObject::connect(&process, &QProcess::errorOccurred, &loop, [&](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            result.spawnError = process.errorString();
            finished = true;
            loop.quit();
        }
    });

    QObject::connect(&process, &QProcess::finished, &loop, [&](int exitCode, QProcess::ExitStatus exitStatus) {
        // Drain any remaining buffered bytes before concluding.
        if (const QString remOut = QString::fromUtf8(process.readAllStandardOutput()); !remOut.isEmpty()) {
            result.standardOutput += remOut;
            if (onChunk) {
                onChunk(remOut);
            }
        }
        if (const QString remErr = QString::fromUtf8(process.readAllStandardError()); !remErr.isEmpty()) {
            result.standardError += remErr;
            if (onChunk) {
                onChunk(remErr);
            }
        }
        result.exitCode = (exitStatus == QProcess::NormalExit) ? exitCode : -1;
        finished = true;
        loop.quit();
    });

    QTimer timeoutTimer;
    timeoutTimer.setSingleShot(true);
    if (request.timeoutMs > 0) {
        QObject::connect(&timeoutTimer, &QTimer::timeout, &loop, [&]() {
            if (!finished) {
                result.timedOut = true;
                process.kill();
                process.waitForFinished(1000);
                finished = true;
                loop.quit();
            }
        });
        timeoutTimer.start(request.timeoutMs);
    }

    process.start(request.program, request.arguments);
    if (!finished) {
        loop.exec();
    }

    return result;
}

bool QtProcessRunner::commandExists(const QString &program) const {
    return !QStandardPaths::findExecutable(program).isEmpty();
}

} // namespace oma::infra
