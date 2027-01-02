// The beacons to find, in the order in which the button goes through them.
//
// The names of the medium and small key are EXAMPLES. Replace them with your own:
// `espet cmd nearby` lists the beacons around the toy with everything that can be
// used here.
#include "beacons.h"

#include "icons.h"

const beacon_t BEACONS[] = {
    {.label = "big key", .icon = ICON_KEY_BIG, .mac = "48:87:2d:9d:cf:5f"},
    {.label = "medium key", .icon = ICON_KEY_MEDIUM, .name = "HUNT-MEDIUM"},
    {.label = "small key", .icon = ICON_KEY_SMALL, .name = "HUNT-SMALL"},
};
const int BEACON_COUNT = sizeof(BEACONS) / sizeof(BEACONS[0]);
