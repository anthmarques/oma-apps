#pragma once

#include "infra/i_privilege_runner.h"

namespace oma::infra {

// Production IPrivilegeRunner executing commands through Polkit's pkexec.
class PkexecPrivilegeRunner : public IPrivilegeRunner {
public:
    explicit PkexecPrivilegeRunner(IProcessRunner &processRunner);

    ProcessOutput runPrivileged(const PrivilegedRequest &request,
                                IProcessRunner::OutputCallback onChunk = nullptr) override;
    bool isAvailable() const override;

private:
    IProcessRunner &processRunner_;
};

} // namespace oma::infra
