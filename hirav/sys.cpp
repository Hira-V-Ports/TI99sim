// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.
//
// sys.cpp -- what compat.cpp needs of Hira-V (Hira-V; not part of ti99sim).
// compat.cpp is hosted, built against newlib's headers, and cannot include
// libu (whose headers need the freestanding <cstdlib>); this unit is built
// freestanding, as the app is, and gives it plain C calls.
#include "libu.hpp"

extern "C" [[noreturn]] void hirav_sys_exit(int code) { u::exit(code); }
