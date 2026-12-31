// The runtime directory a login is given, and the bus that lives in it.

#include "sessionenv.h"

#include <cerrno>
#include <sys/stat.h>
#include <unistd.h>

namespace dm {

std::string runtimeDirectoryFor(uid_t uid)
{
    return "/run/user/" + std::to_string(uid);
}

std::string userBusAddress(const std::string &runtimeDirectory)
{
    return "unix:path=" + runtimeDirectory + "/bus";
}

std::vector<std::string> runtimeEnvironment(const std::string &runtimeDirectory)
{
    return {
            "XDG_RUNTIME_DIR=" + runtimeDirectory,
            "DBUS_SESSION_BUS_ADDRESS=" + userBusAddress(runtimeDirectory),
    };
}

bool ensureRuntimeDirectory(const std::string &directory, uid_t uid, gid_t gid, int *failure)
{
    const auto failed = [failure](int code) {
        if (failure)
            *failure = code;
        return false;
    };

    struct stat state {};
    if (0 == stat(directory.c_str(), &state))
        return true;

    // Made at once by a login beside this one, or by logind between the look above and
    // this call: it is there, which is all that was asked, and it is not ours to re-make.
    if (0 != mkdir(directory.c_str(), 0700))
        return EEXIST == errno ? true : failed(errno);

    // mkdir's mode is cut by the umask of whoever runs it - here, root's - and the owner
    // has to be the account logging in rather than root, or the session cannot open the
    // bus and the keyring sockets inside it.
    if (0 != chmod(directory.c_str(), 0700) || 0 != chown(directory.c_str(), uid, gid)) {
        const int code = errno;
        rmdir(directory.c_str()); // ours, and empty; half a directory helps nobody
        return failed(code);
    }

    return true;
}

} // namespace dm
