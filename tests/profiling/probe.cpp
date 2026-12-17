// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include <caors/profiling/profiling.h>

int main() {
  CAORS_PROFILE_FUNCTION();
  CAORS_PROFILE_THREAD("probe");
  int count = 0;
  {
    CAORS_PROFILE_SCOPE("probe.outer");
    {
      CAORS_PROFILE_DETAIL_SCOPE("probe.inner");
      CAORS_PROFILE_PLOT("probe.count", ++count);
    }
    CAORS_PROFILE_MESSAGE("probe");
  }
  CAORS_PROFILE_FRAME_MARK();
#ifdef CAORS_PROFILE_TRACY
  return count != 1;
#else
  return count != 0;
#endif
}
