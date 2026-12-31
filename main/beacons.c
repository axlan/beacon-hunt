// The beacons to find, in the order in which the button goes through them.
//
// These are EXAMPLES. Replace them with your own: `espet cmd PORT nearby` lists
// the beacons around the toy with everything that can be used here.
#include "beacons.h"

#include "icons.h"

const beacon_t BEACONS[] = {
    {.label = "key", .icon = ICON_KEY, .mac = "48:87:2d:9d:cf:5f"},
    {.label = "star", .icon = ICON_STAR, .name = "HUNT-STAR"},
    {.label = "heart", .icon = ICON_HEART, .name = "HUNT-HEART"},
    {.label = "ghost", .icon = ICON_GHOST, .ibeacon = "7b44b47b-52a1-5381-90c2-f09b6838c5d4/1/4"},
};
const int BEACON_COUNT = sizeof(BEACONS) / sizeof(BEACONS[0]);
