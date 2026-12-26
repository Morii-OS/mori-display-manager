#pragma once

#include <string>
#include <vector>

namespace dm {

struct Config {
    // Separate VTs keep a session's end off the screen; VT1 has the boot splash.
    int greeterVt = 1;
    int sessionVt = 2;
    std::string greeterUser = "cutefish-greeter";
    std::vector<std::string> greeterCommand = {"/usr/bin/cutefish-compositor", "--login"};
    std::string greeterService = "cutefish-dm-greeter";
    std::string sessionService = "cutefish-dm";
    std::vector<std::string> sessionDirectories = {"/usr/local/share/wayland-sessions", "/usr/share/wayland-sessions"};
    // The session to start when nothing says otherwise.
    //
    // Mori's session is mori-wayland; it was cutefish-wayland before the rename, and
    // mori-core still installs that spelling beside the new one so an existing
    // ~/.config and third-party launchers keep working. Which of the two a given system
    // has depends on which mori-core is installed, and a default naming the absent one is
    // not an error anyone sees - startAutologin logs "No session ... to log in to
    // automatically", returns false, and the machine sits at a greeter. So this is a
    // preference resolved against the directories rather than a single id, and the first
    // entry is Mori's own.
    std::vector<std::string> defaultSessionPreference = {"mori-wayland", "cutefish-wayland"};
    // Whatever Session/Default names, which overrides the preference entirely; empty
    // means nothing was configured and the preference decides.
    std::string defaultSession;
    // Logged in without a password once per boot, to `autologinSession` or the
    // default; nobody when empty.
    std::string autologinUser;
    std::string autologinSession;
    // The automatic login again whenever its session ends, rather than the
    // login screen; for the live medium, whose user knows no password.
    bool autologinRelogin = false;
    std::string statePath = "/var/lib/cutefish-dm/state.conf";
    std::string backgroundDirectory = "/var/lib/cutefish-dm/backgrounds";
    std::string runtimeDirectory = "/run/cutefish-dm";

    // The session id to start when nothing named one: the first preference that is
    // actually installed in `sessionDirectories`, or the first preference if none is, so
    // the caller reports the id it wanted rather than an empty one.
    std::string resolveDefaultSession() const;

    // Defaults, overridden by whatever `path` sets.
    static Config load(const std::string &path = "/etc/cutefish-dm.conf");
};

// Splits a command line at white space; double quotes group, and three in a
// row stand for a quote character.
std::vector<std::string> splitCommand(const std::string &command);

} // namespace dm
