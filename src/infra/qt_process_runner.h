#pragma once

#include "infra/i_process_runner.h"

namespace oma::infra {

// Production IProcessRunner backed by QProcess.
// Intended to be invoked on a worker thread (or from the headless CLI), never
// synchronously on the GUI thread.
class QtProcessRunner : public IProcessRunner {
public:
    ProcessOutput run(const ProcessRequest &request, OutputCallback onChunk = nullptr) override;
    bool commandExists(const QString &program) const override;
};

} // namespace oma::infra
