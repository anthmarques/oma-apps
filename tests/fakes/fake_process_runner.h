#pragma once

#include "infra/i_process_runner.h"

#include <QPair>
#include <QSet>
#include <QVector>
#include <functional>

namespace oma::testing {

// Deterministic fake IProcessRunner for unit tests.
// Records every invocation and returns pre-configured ProcessOutput values.
class FakeProcessRunner : public infra::IProcessRunner {
public:
    using Matcher = std::function<bool(const infra::ProcessRequest &)>;

    void setCommandExists(const QString &program, bool exists) {
        if (exists) {
            existingCommands_.insert(program);
        } else {
            existingCommands_.remove(program);
        }
    }

    void addResponse(const QString &program, const QStringList &arguments, infra::ProcessOutput output) {
        routes_.push_back({
            [program, arguments](const infra::ProcessRequest &req) {
                return req.program == program && req.arguments == arguments;
            },
            std::move(output),
        });
    }

    void addMatcherResponse(Matcher matcher, infra::ProcessOutput output) {
        routes_.push_back({std::move(matcher), std::move(output)});
    }

    infra::ProcessOutput run(const infra::ProcessRequest &request, OutputCallback onChunk = nullptr) override {
        recordedRequests_.push_back(request);
        for (const auto &route : routes_) {
            if (route.first(request)) {
                if (onChunk && !route.second.standardOutput.isEmpty()) {
                    onChunk(route.second.standardOutput);
                }
                if (onChunk && !route.second.standardError.isEmpty()) {
                    onChunk(route.second.standardError);
                }
                return route.second;
            }
        }
        return infra::ProcessOutput{
            .started = false,
            .exitCode = -1,
            .spawnError = QStringLiteral("No fake route configured for: %1 %2")
                              .arg(request.program, request.arguments.join(QLatin1Char(' '))),
        };
    }

    bool commandExists(const QString &program) const override { return existingCommands_.contains(program); }

    const QVector<infra::ProcessRequest> &recordedRequests() const { return recordedRequests_; }

    int countCalls(const QString &program, const QString &firstArg = {}) const {
        int count = 0;
        for (const auto &req : recordedRequests_) {
            if (req.program == program && (firstArg.isEmpty() || (!req.arguments.isEmpty() && req.arguments[0] == firstArg))) {
                ++count;
            }
        }
        return count;
    }

private:
    QSet<QString> existingCommands_{QStringLiteral("pacman"), QStringLiteral("checkupdates"), QStringLiteral("yay")};
    QVector<QPair<Matcher, infra::ProcessOutput>> routes_;
    QVector<infra::ProcessRequest> recordedRequests_;
};

} // namespace oma::testing
