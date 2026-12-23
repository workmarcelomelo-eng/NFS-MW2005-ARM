// The game's texts in Portuguese (runtime/common/guest_texts.h, pt_br_texts.h) and when the movies show subtitles.
#include "mini_test.h"
#include "guest_texts.h"
#include "key_names.h"
#include <string>
#include <cstring>

static const GuestText kSome[] = {{10u, "dez"}, {20u, "vinte"}, {0x90000000u, "alto"}};

MINI_TEST(GuestTexts, FindsATextByItsHash) {
    EXPECT_EQ(guest_text_find(kSome, 3, 10u), 0);
    EXPECT_EQ(guest_text_find(kSome, 3, 20u), 1);
    EXPECT_EQ(guest_text_find(kSome, 3, 0x90000000u), 2);
}
MINI_TEST(GuestTexts, TextsWithoutATranslationStayAsTheyAre) {
    EXPECT_EQ(guest_text_find(kSome, 3, 9u), -1);
    EXPECT_EQ(guest_text_find(kSome, 3, 15u), -1);
    EXPECT_EQ(guest_text_find(kSome, 3, 0xFFFFFFFFu), -1);
    EXPECT_EQ(guest_text_find(kSome, 0, 10u), -1);
}
MINI_TEST(GuestTexts, TheTableIsSortedAndHasTheAccentsInLatin1) {
    for (int i = 1; i < kPtBrTextCount; ++i) EXPECT_TRUE(kPtBrTexts[i - 1].hash < kPtBrTexts[i].hash);
    const int i = guest_text_find(kPtBrTexts, kPtBrTextCount, 0xA46EFBDCu);   // SUBTITLE_STORY_2_10
    EXPECT_TRUE(i >= 0);
    if (i >= 0) EXPECT_TRUE(!std::strcmp(kPtBrTexts[i].text, "O que foi que eu te falei?"));
    bool tilde = false;
    for (int k = 0; k < kPtBrTextCount; ++k) tilde |= std::strchr(kPtBrTexts[k].text, '\xE3') != nullptr;
    EXPECT_TRUE(tilde);
}
MINI_TEST(GuestTexts, LengthOfTheBlockHoldsEveryText) {
    EXPECT_EQ(guest_texts_size(kSome, 3), 4u + 6u + 5u);
}
// The game asks for its language right after it looked at the movie's name: only that answer says "not English".
MINI_TEST(GuestTexts, OnlyTheQuestionOfAMovieTurnsSubtitlesOn) {
    MovieSubtitles s = {0};
    EXPECT_EQ(movie_subtitles_language(&s, 0u), 0u);      // a menu asks: English
    movie_subtitles_movie(&s, 1);
    EXPECT_EQ(movie_subtitles_language(&s, 0u), 1u);      // the movie asks
    EXPECT_EQ(movie_subtitles_language(&s, 0u), 0u);      // the next one is a menu again
    movie_subtitles_movie(&s, 0);                           // texts in English: as the original
    EXPECT_EQ(movie_subtitles_language(&s, 0u), 0u);
    movie_subtitles_movie(&s, 1);
    EXPECT_EQ(movie_subtitles_language(&s, 5u), 5u);      // another language keeps its number
}
MINI_TEST(GuestTexts, TutorialsKeepTheirOwnLayout) {
    EXPECT_TRUE(movie_is_tutorial("drag_tutorial"));
    EXPECT_TRUE(movie_is_tutorial("PURSUIT_TUTORIAL"));
    EXPECT_TRUE(movie_is_tutorial("speedtrap_tutorial"));
    EXPECT_TRUE(movie_is_tutorial("tollbooth_tutorial"));
    EXPECT_TRUE(movie_is_tutorial("bounty_tutorial"));
    EXPECT_FALSE(movie_is_tutorial("storyfmv_bus12"));
    EXPECT_FALSE(movie_is_tutorial("sprint_tutorial"));
}
// The save and load messages come from another file: the game brings a Brazilian one that its menus never ask for.
MINI_TEST(GuestTexts, SaveMessagesComeFromTheBrazilianFile) {
    EXPECT_TRUE(memcard_texts_asked("memcard/LOCALE_", 1));
    EXPECT_FALSE(memcard_texts_asked("memcard/LOCALE_", 0));   // texts in English, or no such file: as the original
    EXPECT_FALSE(memcard_texts_asked("LANGUAGES\\", 1));       // the other files of the language
    EXPECT_FALSE(memcard_texts_asked("", 1));
}
MINI_TEST_MAIN()

// The controls screen shows the keys' names.
MINI_TEST(KeyNames, FollowTheLanguageOfTheTexts) {
    EXPECT_EQ(std::string(key_name(0xc8, 1)), "Cima");
    EXPECT_EQ(std::string(key_name(0xc8, 0)), "Up");
    EXPECT_EQ(std::string(key_name(0x39, 1)), "Barra esp.");
    EXPECT_EQ(std::string(key_name(0x39, 0)), "Space");
    EXPECT_EQ(std::string(key_name(0x1e, 1)), "A");
    EXPECT_EQ(std::string(key_name(0x1e, 0)), "A");
}
MINI_TEST(KeyNames, BothLanguagesNameTheSameKeys) {
    int named = 0;
    for (uint32_t key = 0; key < 256; ++key) {
        EXPECT_EQ(key_name(key, 0) != nullptr, key_name(key, 1) != nullptr);
        named += key_name(key, 1) != nullptr;
        for (const char* c = key_name(key, 1); c && *c; ++c) EXPECT_TRUE(*c > 0);   // that screen drops the accented letters
    }
    EXPECT_EQ(named, 100);
    EXPECT_TRUE(key_name(0, 1) == nullptr);
}
