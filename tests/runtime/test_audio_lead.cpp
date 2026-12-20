// How far the game's sound writes stay ahead of playback (runtime/guest/audio_mixer.h). Playing past the last
// write repeats old samples, which is heard as crackling.
#include "mini_test.h"
#include "audio_mixer.h"

static std::shared_ptr<PcmVoice> ring(unsigned frames) {
    auto v = std::make_shared<PcmVoice>();
    v->samples.resize(frames * 4);
    v->playing = v->loop = true;
    return v;
}

static void play(PcmMixer& mixer, unsigned frames) {
    std::vector<float> out(frames * 2);
    mixer.render(out.data(), frames);
}

MINI_TEST(AudioLead, ARingThatWasNeverWrittenIsNotCountedAsLate) {
    PcmMixer mixer; auto v = ring(1000); mixer.add(v);
    play(mixer, 300);
    EXPECT_EQ(int(mixer.staleFrames), 0);
}

MINI_TEST(AudioLead, WritesThatArriveInTimeLeaveNothingStale) {
    PcmMixer mixer; auto v = ring(1000); mixer.add(v);
    v->wrote(0, 400);
    play(mixer, 300);
    v->wrote(400, 400);
    play(mixer, 300);
    EXPECT_EQ(int(mixer.staleFrames), 0);
    EXPECT_EQ(int(mixer.lowestLead), 100);
}

MINI_TEST(AudioLead, PlaybackPastTheLastWriteIsCounted) {
    PcmMixer mixer; auto v = ring(1000); mixer.add(v);
    v->wrote(0, 200);
    play(mixer, 250);
    EXPECT_EQ(int(mixer.staleFrames), 50);
    v->wrote(200, 200);   // 50 frames of it are already behind playback
    play(mixer, 150);
    EXPECT_EQ(int(mixer.staleFrames), 50);
    play(mixer, 10);
    EXPECT_EQ(int(mixer.staleFrames), 60);
}

MINI_TEST(AudioLead, AWriteCrossingTheEndOfTheRingContinuesThePreviousOne) {
    PcmMixer mixer; auto v = ring(1000); mixer.add(v);
    v->wrote(0, 900);
    play(mixer, 800);
    v->wrote(900, 300);
    play(mixer, 400);
    EXPECT_EQ(int(mixer.staleFrames), 0);
    play(mixer, 5);
    EXPECT_EQ(int(mixer.staleFrames), 5);
}

MINI_TEST(AudioLead, AWriteSomewhereElseRestartsTheLeadFromThePlayPosition) {
    PcmMixer mixer; auto v = ring(1000); mixer.add(v);
    v->wrote(0, 100);
    play(mixer, 300);
    v->wrote(500, 100);   // the game skipped ahead of playback at 300
    play(mixer, 300);
    EXPECT_EQ(int(mixer.staleFrames), 200);
}

MINI_TEST(AudioLead, AWriteBehindPlaybackIsHeardOneLapLater) {
    PcmMixer mixer; auto v = ring(1000); mixer.add(v);
    v->wrote(0, 200);
    play(mixer, 250);
    v->wrote(200, 30);    // ends at 230, playback is at 250: 950 old frames play before it
    play(mixer, 950);
    EXPECT_EQ(int(mixer.staleFrames), 1000);
    play(mixer, 30);
    EXPECT_EQ(int(mixer.staleFrames), 1000);
}

MINI_TEST(AudioLead, ABufferKeptFullIsNotLate) {
    PcmMixer mixer; auto v = ring(1000); mixer.add(v);
    v->wrote(0, 1000);
    for (int i = 0; i < 50; ++i) { play(mixer, 100); v->wrote((i * 100) % 1000, 100); }
    EXPECT_EQ(int(mixer.staleFrames), 0);
}

MINI_TEST(AudioLead, WritingOverSoundNotYetPlayedReplacesIt) {
    PcmMixer mixer; auto v = ring(1000); mixer.add(v);
    v->wrote(0, 1000);    // the game fills the ring with silence, then starts again from its beginning
    v->wrote(0, 100);
    play(mixer, 150);
    EXPECT_EQ(int(mixer.staleFrames), 50);
}

MINI_TEST_MAIN()
