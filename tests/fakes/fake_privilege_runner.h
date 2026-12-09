#pragma once

#include "infra/i_privilege_runner.h"

#include <QVector>
#include <functional>

namespace oma::testing {

// Deterministic fake IPrivilegeRunner for testing mutation workflows without pkexec.
class FakePrivilegeRunner : public infra::IPrivilegeRunner {
public:
    using Handler = std::function<infra::ProcessOutput(const infra::PrivilegedRequest &,
                                                       infra::IProcessRunner::OutputCallback)>;

    void setAvailable(bool available) { available_ = available; }

    void setNextOutput(infra::ProcessOutput output) {
        handler_ = [output = std::move(output)](const infra::PrivilegedRequest &,
                                                infra::IProcessRunner::OutputCallback onChunk) {
            if (onChunk && !output.standardOutput.isEmpty()) {
                onChunk(output.standardOutput);
            }
            if (onChunk && !output.standardError.isEmpty()) {
                onChunk(output.standardError);
            }
            return output;
        };
    }

    void setHandler(Handler handler) { handler_ = std::move(handler); }

    infra::ProcessOutput runPrivileged(const infra::PrivilegedRequest &request,
                                       infra::IProcessRunner::OutputCallback onChunk = nullptr) override {
        recordedRequests_.push_back(request);
        if (handler_) {
            return handler_(request, std::move(onChunk));
        }
        return {.started = true, .exitCode = 0};
    }

    bool isAvailable() const override { return available_; }

    const QVector<infra::PrivilegedRequest> &recordedRequests() const { return recordedRequests_; }

private:
    bool available_ = true;
    Handler handler_;
    QVector<infra::PrivilegedRequest> recordedRequests_;
};

} // namespace oma::testing
