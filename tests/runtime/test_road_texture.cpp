// runtime/common/road_texture.h, with names from the game's track file.
#include "mini_test.h"
#include "road_texture.h"
using road_texture::onGround;

MINI_TEST(RoadTexture, StreetsAndTheirSurroundingsAreGround) {
    for (const char* n : {"TRNS_ALL_LA_PAVEMENTA_Y", "TRNS_ALL_LZ_SIDEWALKA_0", "RO_GEN_INTERSECTION", "RO_GENFILL_CRK", "RDP_COBBLEPATH", "TRN_DIRTRD01", "TER_CONC_WALK1"})
        EXPECT_TRUE(onGround(n));
}
MINI_TEST(RoadTexture, WallsSignsTreesAndSlopesAreNot) {
    for (const char* n : {"ARC_CONCRETEA", "SGN_ROADCLOSED", "OBJ_BARRIERCONCRETE_01", "ORG_DIRT", "TRNS_CLIFFC_LU_01", "TRN_CT_HILLS", "TRN_WATERFALL_A", "SHD_CP_BD_ROAD_A_03", "ROOF", ""})
        EXPECT_TRUE(!onGround(n));
}
MINI_TEST(RoadTexture, ANameThatFillsItsFieldIsReadNoFurther) {
    char field[32]; std::memset(field, 'A', sizeof field); std::memcpy(field, "TRNS_", 5); std::memcpy(field + 24, "CLIFF", 5);
    EXPECT_TRUE(onGround(field));
}

MINI_TEST_MAIN()
