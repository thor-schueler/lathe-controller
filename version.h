// Copyright (c) Thor Schueler. All rights reserved.
// SPDX-License-Identifier: MIT
#include <stdint.h>

#pragma once

#define FW_VERSION_MAJOR 0
#define FW_VERSION_MINOR 99
#define FW_VERSION_PATCH 0
    // release.py raises these three.
extern const uint32_t FW_BUILD_NUMBER;
    // git commits since the version above last changed, see build_number.py.
    // It is an extern constant so that a new build number only re-compiles version.cpp.
extern const char* const FW_BUILD_COMMIT;
    // short git commit hash, followed by * if there were uncommitted changes.
