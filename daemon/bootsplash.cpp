#include "bootsplash.h"

#include "base/logging.h"
#include "base/paths.h"
#include "base/process.h"

using namespace cutefish;

namespace dm {

namespace {

// How long a program the display manager has stopped waiting for gets to leave on
// its own after SIGTERM, before it is killed outright.
constexpr std::chrono::milliseconds kExitAfterTermPatience {500};

} // namespace

int runBounded(const std::string &program, const std::vector<std::string> &arguments,
               std::chrono::milliseconds patience)
{
    base::Process process;
    process.setOutputForwarded(true);
    int exitCode = -1;
    process.onFinished = [&exitCode](int code, bool crashed) { exitCode = crashed ? -1 : code; };
    if (!process.start(program, arguments))
        return -2;

    if (process.waitForFinished(patience))
        return exitCode;

    // Saying so is the point: a splash client that never answers is a machine where
    // something is wrong, and the login screen that appeared anyway should still be
    // explicable afterwards.
    CF_WARNING(base::LogCategory::defaultCategory())
            << program << "did not finish in" << patience.count() << "ms; it is being stopped";
    process.terminate();
    if (!process.waitForFinished(kExitAfterTermPatience))
        process.kill();
    return -3;
}

std::string splashClient()
{
    return base::paths::findExecutable("plymouth");
}

bool splashRunning(const std::string &client, std::chrono::milliseconds patience)
{
    return !client.empty() && runBounded(client, {"--ping"}, patience) == 0;
}

int splashDeactivate(const std::string &client, std::chrono::milliseconds patience)
{
    return runBounded(client, {"deactivate"}, patience);
}

int splashQuitRetaining(const std::string &client, std::chrono::milliseconds patience)
{
    return runBounded(client, {"quit", "--retain-splash"}, patience);
}

} // namespace dm
