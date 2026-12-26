// The keys of the world map (runtime/common/world_map.h).
#include "mini_test.h"
#include "world_map.h"

MINI_TEST(WorldMap, LeftAndRightZoomAndTheTriggersChangeTheList) {
    EXPECT_EQ(world_map_message(FE_PAD_LEFT, 0), FE_PAD_LTRIGGER);
    EXPECT_EQ(world_map_message(FE_PAD_RIGHT, 0), FE_PAD_RTRIGGER);
    EXPECT_EQ(world_map_message(FE_PAD_LTRIGGER, 0), FE_PAD_LEFT);
    EXPECT_EQ(world_map_message(FE_PAD_RTRIGGER, 0), FE_PAD_RIGHT);
}
MINI_TEST(WorldMap, TheRestAndTheIconPanelStayAsTheyWere) {
    for (uint32_t m : {0x911AB364u, 0x406415E3u, 0xC98356BAu}) EXPECT_EQ(world_map_message(m, 0), m);
    for (uint32_t m : {FE_PAD_LEFT, FE_PAD_RIGHT, FE_PAD_LTRIGGER, FE_PAD_RTRIGGER}) EXPECT_EQ(world_map_message(m, 1), m);
}

MINI_TEST_MAIN()
