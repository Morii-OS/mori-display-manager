// The boot splash, asked with a deadline of its own.

#pragma once

#include <chrono>
#include <string>
#include <vector>

namespace dm {

// How long one round trip to the splash may take before the display manager
// stops waiting for it. Two seconds is far more than a healthy plymouth client
// uses - measured on the test machine at well under a second for the whole
// --ping plus deactivate round trip - and the login screen must not be held up
// by a program that has no part in getting anyone logged in.
static constexpr std::chrono::milliseconds kSplashCallPatience {2000};

// Runs a program to its end with this process's output, but never past
// `patience`. Its exit code; -2 when it cannot be started; -3 when it was still
// running when its deadline passed, in which case it is stopped here rather than
// left behind running over the login screen.
int runBounded(const std::string &program, const std::vector<std::string> &arguments,
               std::chrono::milliseconds patience);

// Where the plymouth client is; empty when this machine has no plymouth at all,
// which is the common case for a system that boots straight into a text console.
std::string splashClient();

// True when a splash is on the display. A client that gives no answer is taken
// for no splash: there is nothing then to hand over, and less reason than ever to
// wait for it.
bool splashRunning(const std::string &client,
                   std::chrono::milliseconds patience = kSplashCallPatience);

// Asks the splash to give up the display with its last frame left on it, so a VT
// can be taken over that frame instead of over a text console.
int splashDeactivate(const std::string &client,
                     std::chrono::milliseconds patience = kSplashCallPatience);

// The splash is finished with: ask it to quit, keeping its last frame until
// whatever takes the display draws over it.
int splashQuitRetaining(const std::string &client,
                        std::chrono::milliseconds patience = kSplashCallPatience);

} // namespace dm
