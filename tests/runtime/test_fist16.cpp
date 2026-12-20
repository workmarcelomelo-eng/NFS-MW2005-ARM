// fistp m16 (the lifted x87 store). Most Wanted turns every engine sample into 16 bits with it at 0x004E179C and then
// tests for 0x8000, the value the x87 stores when the number does not fit, to clamp the sample. A store that wraps
// instead turns the loudest samples of the engine into clicks.
#include "mini_test.h"
#include "recomp32/recomp_types.h"

static const uint16_t kNearest = 0x037F, kChop = 0x0F7F;

MINI_TEST(Fist16, ValuesThatFitAreRoundedAndStored) {
    EXPECT_EQ(int(fp_round_to_i16(1234.4, kNearest)), 1234);
    EXPECT_EQ(int(fp_round_to_i16(-1234.6, kNearest)), -1235);
    EXPECT_EQ(int(fp_round_to_i16(-1234.6, kChop)), -1234);
    EXPECT_EQ(int(fp_round_to_i16(32767.0, kNearest)), 32767);
    EXPECT_EQ(int(fp_round_to_i16(-32768.0, kNearest)), -32768);
}

MINI_TEST(Fist16, ValuesThatDoNotFitStoreTheIntegerIndefinite) {
    EXPECT_EQ(int(fp_round_to_i16(33104.0, kNearest)), -32768);   // peak of GIN_VW_Cabriolet.gin
    EXPECT_EQ(int(fp_round_to_i16(-33104.0, kNearest)), -32768);
    EXPECT_EQ(int(fp_round_to_i16(1e12, kNearest)), -32768);
    EXPECT_EQ(int(fp_round_to_i16(std::nan(""), kNearest)), -32768);
}

MINI_TEST(Fist16, RoundingHappensBeforeTheRangeCheck) {
    EXPECT_EQ(int(fp_round_to_i16(32767.4, kNearest)), 32767);
    EXPECT_EQ(int(fp_round_to_i16(32767.6, kNearest)), -32768);
    EXPECT_EQ(int(fp_round_to_i16(32767.6, kChop)), 32767);
}

MINI_TEST_MAIN()
