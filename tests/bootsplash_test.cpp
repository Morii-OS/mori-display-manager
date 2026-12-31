// The boot splash is asked with a deadline: a client that does not answer must not be
// able to hold the login screen.

#include <gtest/gtest.h>

#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <csignal>
#include <cstring>
#include <optional>
#include <string>
#include <thread>

#include <sys/stat.h>
#include <unistd.h>

#include "base/file.h"

#include "daemon/bootsplash.h"

using namespace cutefish;
using namespace std::chrono_literals;
using dm::runBounded;
using dm::splashClient;
using dm::splashDeactivate;
using dm::splashQuitRetaining;
using dm::splashRunning;

namespace {

constexpr char kAbsent[] = "/nonexistent/cutefish-dm-test-no-such-program";

// Long enough that a healthy call is nowhere near it, short enough that the suite
// does not spend its time waiting on a program that is only pretending to stall.
constexpr std::chrono::milliseconds kTestPatience {250};

void writeScript(const std::string &path, const std::string &body)
{
    ASSERT_TRUE(base::file::writeAtomically(path, "#!/bin/sh\n" + body + "\n"));
    ASSERT_EQ(::chmod(path.c_str(), 0755), 0);
}

// A splash client that never answers: it says who it is, then stays. The sleep ends by
// itself in a minute in case this test ever leaves one behind.
void writeHangingClient(const std::string &directory, const std::string &pidFile)
{
    writeScript(directory + "/plymouth", "echo $$ > " + pidFile + "\nsleep 60");
}

// Gone, rather than a zombie the display manager left behind and nobody collected.
bool stopped(pid_t pid)
{
    for (int tries = 0; tries < 60; ++tries) {
        if (::kill(pid, 0) != 0 && errno == ESRCH)
            return true;
        std::this_thread::sleep_for(50ms);
    }
    return false;
}

pid_t readPid(const std::string &pidFile)
{
    std::FILE *file = std::fopen(pidFile.c_str(), "re");
    if (!file)
        return -1;
    long pid = -1;
    const int read = std::fscanf(file, "%ld", &pid);
    std::fclose(file);
    return read == 1 ? pid_t(pid) : -1;
}

} // namespace

TEST(BootSplashTest, TheExitCodeIsThePrograms)
{
    base::file::TemporaryDirectory directory {"/tmp", "dm-splash"};
    writeScript(directory.path() + "/client", "exit 7");
    EXPECT_EQ(runBounded(directory.path() + "/client", {}, 5s), 7);
}

TEST(BootSplashTest, AProgramThatIsNotThereIsSaidSo)
{
    EXPECT_EQ(runBounded(kAbsent, {}, 5s), -2);
}

TEST(BootSplashTest, ACallThatOutrunsItsDeadlineIsStopped)
{
    base::file::TemporaryDirectory directory {"/tmp", "dm-splash"};
    const std::string pidFile = directory.path() + "/pid";
    writeHangingClient(directory.path(), pidFile);

    const auto started = std::chrono::steady_clock::now();
    EXPECT_EQ(runBounded(directory.path() + "/plymouth", {"--ping"}, kTestPatience), -3);
    const auto took = std::chrono::steady_clock::now() - started;
    EXPECT_LT(std::chrono::duration_cast<std::chrono::milliseconds>(took), 5s)
            << "the deadline did not bound the call";
    // The client had started, and it is not left running over anyone's login screen.
    ASSERT_GT(readPid(pidFile), 0);
    EXPECT_TRUE(stopped(readPid(pidFile)));
}

TEST(BootSplashTest, AClientThatIgnoresTheFirstGoodbyeIsKilled)
{
    base::file::TemporaryDirectory directory {"/tmp", "dm-splash"};
    const std::string pidFile = directory.path() + "/pid";
    writeScript(directory.path() + "/plymouth",
                "trap '' TERM\necho $$ > " + pidFile + "\nsleep 120");

    EXPECT_EQ(runBounded(directory.path() + "/plymouth", {"deactivate"}, kTestPatience), -3);
    ASSERT_GT(readPid(pidFile), 0);
    EXPECT_TRUE(stopped(readPid(pidFile)));
}

TEST(BootSplashTest, OnlyASplashThatAnswersIsASplash)
{
    base::file::TemporaryDirectory directory {"/tmp", "dm-splash"};

    writeScript(directory.path() + "/plymouth", "[ \"$1\" = \"--ping\" ] && exit 0\nexit 1");
    EXPECT_TRUE(splashRunning(directory.path() + "/plymouth", kTestPatience));

    // A plymouth that is installed but has no daemon answering - the usual state once
    // the splash is gone - is no splash, and costs one deadline rather than a wait.
    writeScript(directory.path() + "/plymouth", "exit 1");
    EXPECT_FALSE(splashRunning(directory.path() + "/plymouth", kTestPatience));

    writeHangingClient(directory.path(), directory.path() + "/pid");
    const auto started = std::chrono::steady_clock::now();
    EXPECT_FALSE(splashRunning(directory.path() + "/plymouth", kTestPatience));
    EXPECT_LT(std::chrono::duration_cast<std::chrono::milliseconds>(
                      std::chrono::steady_clock::now() - started),
              5s);
}

TEST(BootSplashTest, NoPlymouthAtAllIsAnsweredWithoutStartingOne)
{
    // The common case: a system that boots to a text console has no plymouth to ask.
    EXPECT_FALSE(splashRunning(std::string(), kTestPatience));
}

TEST(BootSplashTest, TheSplashClientIsThePlymouthTheSystemHas)
{
    // The display manager asks the plymouth the system installed rather than one it
    // invents a path to. base::paths::findExecutable searches ~/.local/bin and the
    // system's binary directories - not $PATH, which a service's environment says more
    // about the unit that started it than about the machine - and answers empty when
    // there is no executable plymouth. A build runner usually has none, so what is
    // always true is that the answer is either nothing at all or a real, executable
    // plymouth, and that either way it needs no building: the empty case is what the
    // splash-free boot costs, and it is answered without starting a client.
    const std::string found = splashClient();
    if (found.empty()) {
        // A splash is only a splash that answers, and there is nothing to ask.
        EXPECT_FALSE(splashRunning(found, kTestPatience));
        return;
    }

    EXPECT_EQ(found.compare(found.size() - std::strlen("/plymouth"), std::strlen("/plymouth"),
                            "/plymouth"), 0);
    EXPECT_EQ(::access(found.c_str(), X_OK), 0);
}

TEST(BootSplashTest, TheVerbsAskedOfTheSplash)
{
    base::file::TemporaryDirectory directory {"/tmp", "dm-splash"};
    const std::string log = directory.path() + "/verbs";
    // What plymouth was called with, recorded per call. Its reply code comes from the
    // environment the display manager passes down, because that code is the only thing
    // the display manager has to decide on.
    writeScript(directory.path() + "/plymouth", "echo \"$*\" >> " + log + "\nexit ${DM_REPLY:-0}");

    EXPECT_EQ(splashDeactivate(directory.path() + "/plymouth", kTestPatience), 0);
    EXPECT_EQ(splashQuitRetaining(directory.path() + "/plymouth", kTestPatience), 0);
    ASSERT_EQ(::setenv("DM_REPLY", "1", 1), 0);
    EXPECT_EQ(splashDeactivate(directory.path() + "/plymouth", kTestPatience), 1);
    ASSERT_EQ(::unsetenv("DM_REPLY"), 0);

    const std::optional<std::string> recorded = base::file::read(log);
    ASSERT_TRUE(recorded.has_value());
    EXPECT_EQ(*recorded, "deactivate\nquit --retain-splash\ndeactivate\n");
}
