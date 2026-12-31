// The runtime directory a login is given, and the bus that lives in it.

#ifndef CUTEFISH_DM_SESSIONENV_H
#define CUTEFISH_DM_SESSIONENV_H

#include <sys/types.h>

#include <string>
#include <vector>

namespace dm {

// Where a user's running session keeps its sockets. This is the path logind makes for a
// session it starts itself, the one systemd's user manager listens on and the one
// dbus-user-session puts its socket in, so naming it here names what is already on the
// disk rather than a directory of the display manager's own.
std::string runtimeDirectoryFor(uid_t uid);

// The address of the user's bus, which is the socket in that directory. The toolkit's
// sd-bus finds the bus without being told - it falls back to this path when the variable
// below is absent - but libdbus and GLib's GDBus do not, and they are what the
// applications a person installs are written against.
std::string userBusAddress(const std::string &runtimeDirectory);

// The variables the login is handed, in the NAME=value form PAM takes. A program started
// from the session inherits them, which is the whole point: an application asked to
// remember a password sends it to org.freedesktop.secrets on the session bus, and with no
// bus to ask it keeps asking the person instead.
std::vector<std::string> runtimeEnvironment(const std::string &runtimeDirectory);

// The directory itself, made only when the machine has not already made it. An existing
// one is left exactly as it is - it belongs to logind or to the login before this one, and
// rewriting its mode or its owner would take a running session's sockets away from it.
//
// A login does not fail when this fails: the caller starts the session without a bus,
// which is the way it was before, rather than leaving a person at the login screen over a
// directory. `failure` takes errno when the directory could not be made.
bool ensureRuntimeDirectory(const std::string &directory, uid_t uid, gid_t gid, int *failure);

} // namespace dm

#endif // CUTEFISH_DM_SESSIONENV_H
