#include "config.h"

#include "base/settings.h"
#include "sessions.h"
#include "base/strings.h"

#include <unistd.h>

using namespace cutefish;

namespace dm {

Config Config::load(const std::string &path)
{
    Config config;
    if (access(path.c_str(), F_OK) != 0)
        return config;

    const base::Settings settings(path);

    config.greeterVt = int(settings.intValue("Greeter/Vt", config.greeterVt));
    config.greeterUser = settings.stringValue("Greeter/User", config.greeterUser);
    if (settings.contains("Greeter/Command"))
        config.greeterCommand = splitCommand(settings.stringValue("Greeter/Command"));
    config.greeterService = settings.stringValue("Greeter/Service", config.greeterService);

    config.sessionVt = int(settings.intValue("Session/Vt", config.sessionVt));
    config.sessionService = settings.stringValue("Session/Service", config.sessionService);
    if (settings.contains("Session/Directories"))
        config.sessionDirectories = base::strings::split(settings.stringValue("Session/Directories"), ':',
                                                         base::strings::SplitBehavior::SkipEmptyParts);
    // An explicit Session/Default wins outright, including when it names a session this
    // program knows nothing about: that is an operator's choice, and silently replacing it
    // with a preference would make a configured system start something other than the
    // session it was configured to start.
    config.defaultSession = settings.stringValue("Session/Default", std::string());

    config.autologinUser = settings.stringValue("Autologin/User", config.autologinUser);
    config.autologinSession = settings.stringValue("Autologin/Session", config.autologinSession);
    config.autologinRelogin = settings.boolValue("Autologin/Relogin", config.autologinRelogin);

    config.runtimeDirectory = settings.stringValue("Daemon/RuntimeDirectory", config.runtimeDirectory);
    config.statePath = settings.stringValue("Daemon/StatePath", config.statePath);

    return config;
}

std::vector<std::string> splitCommand(const std::string &command)
{
    std::vector<std::string> arguments;
    std::string argument;
    int quotes = 0;
    bool inQuote = false;

    for (const char c : command) {
        if (c == '"') {
            // The third quote in a row is a literal one.
            if (++quotes == 3) {
                quotes = 0;
                argument += c;
            }
            continue;
        }
        if (quotes) {
            if (quotes == 1)
                inQuote = !inQuote;
            quotes = 0;
        }
        if (!inQuote && base::strings::isAsciiWhitespace(c)) {
            if (!argument.empty()) {
                arguments.push_back(argument);
                argument.clear();
            }
        } else {
            argument += c;
        }
    }
    if (!argument.empty())
        arguments.push_back(argument);

    return arguments;
}

// The installed session this program should start when nobody named one. Checking the
// directories rather than trusting the name is the whole point: an id that is not on disk
// does not fail loudly, it logs one line and leaves the machine at the greeter, which reads
// as a login that will not work rather than as a session that is not installed.
std::string Config::resolveDefaultSession() const
{
    if (!defaultSession.empty())
        return defaultSession;

    const std::vector<SessionEntry> installed = findSessions(sessionDirectories);
    for (const std::string &id : defaultSessionPreference)
        for (const SessionEntry &entry : installed)
            if (entry.id == id)
                return id;

    // Nothing Mori prefers is installed. Reporting the first preference is still the right
    // answer: it names what the configuration wanted, which is what the caller logs.
    return defaultSessionPreference.empty() ? std::string() : defaultSessionPreference.front();
}

} // namespace dm
