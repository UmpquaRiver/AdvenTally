// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace adv {

/** True if the command line asks for --headless or --test-mode. */
bool wantsHeadless(int argc, char *argv[]);
/** Run the core with no UI (creates its own QCoreApplication). */
int runHeadless(int argc, char *argv[]);

} // namespace adv
