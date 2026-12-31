// The login's runtime directory, the bus inside it, and the keyring that depends on both.

#include <gtest/gtest.h>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include "common/sessionenv.h"
#include "daemon/sessions.h"

using namespace dm;
namespace fs = std::filesystem;

namespace {

// The stack the display manager authenticates a login against, read from the source tree:
// it is the file the package installs, so a line dropped here is a line missing from every
// system built from this commit.
std::vector<std::string> pamStack(const char *file)
{
    const fs::path path = fs::path(__FILE__).parent_path().parent_path() / "data" / file;
    std::ifstream stream(path);
    std::vector<std::string> lines;
    for (std::string line; std::getline(stream, line);)
        lines.push_back(line);
    return lines;
}

// The line without its leading whitespace. The first word of it is the type, and a `-`
// before the type is what makes a module's failure ignorable.
std::string trimmed(const std::string &line)
{
    const size_t first = line.find_first_not_of(" \t");
    return first == std::string::npos ? std::string() : line.substr(first);
}

bool isType(const std::string &line, const std::string &type)
{
    const std::string rule = trimmed(line);
    return rule.rfind(type, 0) == 0 || rule.rfind("-" + type, 0) == 0;
}

std::vector<std::string> keyringLines(const std::vector<std::string> &stack)
{
    std::vector<std::string> found;
    for (const std::string &line : stack) {
        if (line.find("pam_gnome_keyring.so") != std::string::npos)
            found.push_back(line);
    }
    return found;
}

int positionOf(const std::vector<std::string> &stack, const std::string &needle)
{
    for (size_t i = 0; i < stack.size(); ++i) {
        if (stack[i].find(needle) != std::string::npos)
            return int(i);
    }
    return -1;
}

struct stat stateOf(const fs::path &path)
{
    struct stat state {};
    if (0 != stat(path.c_str(), &state))
        errno = 0;
    return state;
}

mode_t modeOf(const fs::path &path)
{
    return stateOf(path).st_mode & 07777;
}

class SessionEnvironmentTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        const char *name = ::testing::UnitTest::GetInstance()->current_test_info()->name();
        directory = fs::temp_directory_path() / (std::string("dm-sessionenv-") + name);
        fs::remove_all(directory);
        fs::create_directories(directory);
    }

    void TearDown() override { fs::remove_all(directory); }

    fs::path directory;
};

} // namespace

// (1) A first login on a fresh system. These two variables are the whole of what the
// session needs to be able to find the bus: the shell's own sd-bus falls back to the
// directory when they are absent, but an application written against libdbus or GDBus has
// no fallback - it asks nothing, reaches nothing, and asks the person for the password
// again instead.
TEST_F(SessionEnvironmentTest, AFreshLoginIsGivenItsRuntimeDirectoryAndTheBusInsideIt)
{
    const std::vector<std::string> environment = runtimeEnvironment("/run/user/1000");
    ASSERT_EQ(2u, environment.size());
    EXPECT_EQ("XDG_RUNTIME_DIR=/run/user/1000", environment[0]);
    EXPECT_EQ("DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus", environment[1]);
}

// (2) A person with an account already on the machine. The directory belongs to the
// account's uid, so two people on one machine - and an upgrade that keeps the account and
// the keyring inside it - are given their own and never one another's credentials.
TEST_F(SessionEnvironmentTest, EachAccountIsGivenTheDirectoryOfItsOwnUid)
{
    EXPECT_EQ("/run/user/1000", runtimeDirectoryFor(1000));
    EXPECT_EQ("/run/user/1001", runtimeDirectoryFor(1001));
    EXPECT_EQ("unix:path=/run/user/1001/bus", userBusAddress(runtimeDirectoryFor(1001)));

    // Nothing here collides with what the session is handed besides: the seat, the VT and
    // the session type come from the daemon and these two from the account, and a variable
    // named twice with two answers is a login whose keyring depends on which one won.
    const SessionEntry entry {"mori-wayland", "Mori OS (Wayland)", {"/usr/bin/cutefish-wayland-session"},
            {"Mori", "Cutefish"}};
    std::vector<std::string> merged = sessionEnvironment(entry, 2);
    const std::vector<std::string> runtime = runtimeEnvironment(runtimeDirectoryFor(1001));
    ASSERT_EQ(2u, runtime.size());
    merged.insert(merged.end(), runtime.begin(), runtime.end());

    for (const std::string &variable : merged) {
        const size_t equals = variable.find('=');
        ASSERT_NE(std::string::npos, equals) << variable;
        EXPECT_LT(0u, equals) << variable;
        EXPECT_EQ(std::string::npos, variable.find('\n')) << variable;
        const std::string name = variable.substr(0, equals);
        const int named = int(std::count_if(merged.begin(), merged.end(),
                                            [&name, equals](const std::string &other) {
                                                return other.size() > equals && other.substr(0, equals) == name
                                                        && other[equals] == '=';
                                            }));
        EXPECT_EQ(1, named) << name << " is given twice";
    }
    EXPECT_NE(merged.end(), std::find(merged.begin(), merged.end(), runtime[0]));
    EXPECT_NE(merged.end(), std::find(merged.begin(), merged.end(), runtime[1]));
}

// (3) A reboot, and then a login. Whether the runtime directory is there when the login
// arrives depends on what logind did while the machine came up, and the login must not
// care: it is made when it is missing, at the mode every other session starter uses and
// owned by the person logging in rather than by root, who is who runs this.
TEST_F(SessionEnvironmentTest, TheDirectoryIsMadeWhenTheMachineHasNotMadeIt)
{
    const fs::path path = directory / "run" / "user" / "1000";
    fs::create_directories(path.parent_path());
    ASSERT_FALSE(fs::exists(path));

    int failure = 0;
    ASSERT_TRUE(ensureRuntimeDirectory(path.string(), getuid(), getgid(), &failure)) << strerror(failure);
    ASSERT_TRUE(fs::is_directory(path));
    EXPECT_EQ(0700u, modeOf(path));
    EXPECT_EQ(getuid(), stateOf(path).st_uid);
    EXPECT_EQ(getgid(), stateOf(path).st_gid);
}

// (4) Logging out and in again, and a reboot onto a directory logind made first. An
// existing directory is left exactly as it is: its mode and its owner belong to whoever
// made it, and what is inside it - a bus socket, a pipewire socket, the keyring's own
// directory - is what the next session is going to use.
TEST_F(SessionEnvironmentTest, AnExistingDirectoryIsLeftExactlyAsItIs)
{
    const fs::path path = directory / "run" / "user" / "1000";
    fs::create_directories(path);
    fs::permissions(path, fs::perms::owner_all | fs::perms::group_read, fs::perm_options::replace);
    const fs::path socket = path / "bus";
    std::ofstream(socket) << "not a socket, but it stays";

    int failure = 0;
    ASSERT_TRUE(ensureRuntimeDirectory(path.string(), getuid(), getgid(), &failure)) << strerror(failure);
    EXPECT_EQ(0740u, modeOf(path));
    ASSERT_TRUE(fs::exists(socket));

    // The login after this one, onto the same directory: the same answer, the same
    // directory, and what the last session left in it still there.
    ASSERT_TRUE(ensureRuntimeDirectory(path.string(), getuid(), getgid(), &failure)) << strerror(failure);
    EXPECT_EQ(0740u, modeOf(path));
    EXPECT_TRUE(fs::exists(socket));
}

// (5) An application storing a credential. It asks for org.freedesktop.secrets over the
// session bus, so the address has to name the socket that bus is actually listening on -
// the one dbus-user-session puts in the runtime directory - and the strings have to be the
// shape PAM takes and execve passes on: a name, one `=`, a value.
TEST_F(SessionEnvironmentTest, TheBusIsTheOneAnApplicationAsksFor)
{
    const std::string path = runtimeDirectoryFor(1000);
    const std::string address = userBusAddress(path);
    const std::string prefix = "unix:path=";
    ASSERT_EQ(0u, address.rfind(prefix, 0)) << address;
    EXPECT_EQ(path + "/bus", address.substr(prefix.size()));

    for (const std::string &variable : runtimeEnvironment(path)) {
        const size_t equals = variable.find('=');
        ASSERT_NE(std::string::npos, equals) << variable;
        EXPECT_LT(0u, equals) << variable;
        EXPECT_LT(equals, variable.size() - 1) << variable;
    }
}

// (6) A wrong password, and every other login that never reaches the session: nothing of
// the account's is touched before the account is proved, and a directory that cannot be
// made leaves no half of itself behind and says why, so the login that follows starts from
// the same disk the last one left.
TEST_F(SessionEnvironmentTest, ADirectoryThatCannotBeMadeLeavesNothingBehind)
{
    const fs::path path = directory / "nowhere" / "1000";
    int failure = 0;
    EXPECT_FALSE(ensureRuntimeDirectory(path.string(), getuid(), getgid(), &failure));
    EXPECT_EQ(ENOENT, failure) << strerror(failure);
    EXPECT_FALSE(fs::exists(path));
}

// (7) A machine with no keyring to unlock. Both keyring lines are optional, so the module
// being absent - or failing - leaves a person able to log in with a keyring that stays
// locked rather than unable to log in at all, and the module is asked for the password only
// after the stack that checks it has run, which is the only moment a login password exists
// to unlock a keyring with.
TEST_F(SessionEnvironmentTest, TheStackUnlocksTheKeyringWithoutRequiringIt)
{
    const std::vector<std::string> stack = pamStack("cutefish-dm.pam");
    const std::vector<std::string> keyring = keyringLines(stack);
    ASSERT_EQ(2u, keyring.size()) << "the stack needs one auth line and one session line for the keyring";

    int auth = -1;
    int session = -1;
    for (size_t i = 0; i < stack.size(); ++i) {
        if (stack[i].find("pam_gnome_keyring.so") == std::string::npos)
            continue;
        if (isType(stack[i], "auth"))
            auth = int(i);
        else if (isType(stack[i], "session"))
            session = int(i);
    }
    ASSERT_LT(-1, auth) << "no auth line: the keyring would never be given the login password";
    ASSERT_LT(-1, session) << "no session line: the keyring daemon would never be started";

    for (const std::string &line : keyring) {
        const std::string rule = trimmed(line);
        EXPECT_EQ('-', rule[0]) << line << ": a missing keyring must not stop a login";
        EXPECT_NE(std::string::npos, rule.find("optional")) << line;
    }

    const int commonAuth = positionOf(stack, "@include common-auth");
    ASSERT_LT(-1, commonAuth);
    EXPECT_LT(commonAuth, auth) << "the password is not known before the stack that checks it";
    EXPECT_LT(auth, session) << "the daemon is started for a session whose password is proved";
    EXPECT_NE(std::string::npos, stack[size_t(session)].find("auto_start"))
            << "without auto_start the module unlocks a keyring no one started";
}

// The login screen is its own user and has no password to unlock anything with; a keyring
// line there would ask it to open a keyring that has no owner.
TEST_F(SessionEnvironmentTest, TheLoginScreenHoldsNoKeyring)
{
    const std::vector<std::string> greeter = pamStack("cutefish-dm-greeter.pam");
    EXPECT_TRUE(keyringLines(greeter).empty());
    ASSERT_LT(-1, positionOf(greeter, "pam_permit.so"));
}
