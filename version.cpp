// Copyright (c) theRealThor. All rights reserved.
// SPDX-License-Identifier: MIT

/*
 * The build number and commit come from version_build.h, which build_number.py writes before each build.
 * Only this file includes it, so a new build number does not re-compile anything else.
 */
#include "version.h"

#if !__has_include("version_build.h")
#error "version_build.h is missing. Run build_number.py with Python before building."
#else
#include "version_build.h"

const uint32_t FW_BUILD_NUMBER = FW_GIT_BUILD_NUMBER;
const char* const FW_BUILD_COMMIT = FW_GIT_BUILD_COMMIT;
#endif
