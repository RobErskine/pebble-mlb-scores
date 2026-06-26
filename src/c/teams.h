// MLB team table: maps a Stats API team id to its bundled logo resource.
// Generated to mirror scripts/fetch_logos.py (same 30 ids). The pkjs side sends
// numeric team ids in the LIST/DETAIL messages; the watch looks up the logo here.
#pragma once
#include <pebble.h>

typedef struct {
  uint16_t id;
  uint32_t logo_resource;  // RESOURCE_ID_LOGO_<id>
} TeamEntry;

// Logos are only bundled for the 64-colour platforms (the white-chip PNGs are
// invisible on B&W displays). On B&W platforms (aplite/diorite/flint) the logo
// resources aren't bundled, so guard the table out and return 0 there.
#ifndef PBL_BW

static const TeamEntry TEAMS[] = {
  {108, RESOURCE_ID_LOGO_108}, {109, RESOURCE_ID_LOGO_109},
  {110, RESOURCE_ID_LOGO_110}, {111, RESOURCE_ID_LOGO_111},
  {112, RESOURCE_ID_LOGO_112}, {113, RESOURCE_ID_LOGO_113},
  {114, RESOURCE_ID_LOGO_114}, {115, RESOURCE_ID_LOGO_115},
  {116, RESOURCE_ID_LOGO_116}, {117, RESOURCE_ID_LOGO_117},
  {118, RESOURCE_ID_LOGO_118}, {119, RESOURCE_ID_LOGO_119},
  {120, RESOURCE_ID_LOGO_120}, {121, RESOURCE_ID_LOGO_121},
  {133, RESOURCE_ID_LOGO_133}, {134, RESOURCE_ID_LOGO_134},
  {135, RESOURCE_ID_LOGO_135}, {136, RESOURCE_ID_LOGO_136},
  {137, RESOURCE_ID_LOGO_137}, {138, RESOURCE_ID_LOGO_138},
  {139, RESOURCE_ID_LOGO_139}, {140, RESOURCE_ID_LOGO_140},
  {141, RESOURCE_ID_LOGO_141}, {142, RESOURCE_ID_LOGO_142},
  {143, RESOURCE_ID_LOGO_143}, {144, RESOURCE_ID_LOGO_144},
  {145, RESOURCE_ID_LOGO_145}, {146, RESOURCE_ID_LOGO_146},
  {147, RESOURCE_ID_LOGO_147}, {158, RESOURCE_ID_LOGO_158},
};

#define TEAM_COUNT (sizeof(TEAMS) / sizeof(TEAMS[0]))

static inline uint32_t team_logo_resource(uint16_t id) {
  for (unsigned i = 0; i < TEAM_COUNT; i++) {
    if (TEAMS[i].id == id) return TEAMS[i].logo_resource;
  }
  return 0;
}

#else  // PBL_BW: logos not bundled on B&W platforms.

static inline uint32_t team_logo_resource(uint16_t id) {
  (void) id;
  return 0;
}

#endif
