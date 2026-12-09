#include "infra/pkexec_privilege_runner.h"

namespace oma::infra {

PkexecPrivilegeRunner::PkexecPrivilegeRunner(IProcessRunner &processRunner) : processRunner_(processRunner) {}

ProcessOutput PkexecPrivilegeRunner::runPrivileged(const PrivilegedRequest &request,
                                                   IProcessRunner::OutputCallback onChunk) {
    QStringList args;
    args.reserve(request.arguments.size() + 1);
    args.push_back(request.program);
    args.append(request.arguments);

    return processRunner_.run(
        ProcessRequest{
            .program = QStringLiteral("pkexec"),
            .arguments = args,
            .forceCLocale = true,
            .timeoutMs = request.timeoutMs,
        },
        std::move(onChunk));
}

bool PkexecPrivilegeRunner::isAvailable() const {
    return processRunner_.commandExists(QStringLiteral("pkexec"));
}

} // namespace oma::infra
