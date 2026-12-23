/* The game's texts in Portuguese (pt_br_texts.h, made from text/pt_br.txt) in the place of the English ones of its
 * language file, and subtitles in the movies. Used by shims_mw.c; the game's own files stay as they are. */
#pragma once
#include <stdint.h>
#include <string.h>
#include <strings.h>
#include "pt_br_texts.h"

/* Index of the text with this hash in a table sorted by hash, or -1. */
static inline int guest_text_find(const GuestText* texts, int count, uint32_t hash) {
    int low = 0, high = count - 1;
    while (low <= high) {
        const int middle = (low + high) / 2;
        if (texts[middle].hash == hash) return middle;
        if (texts[middle].hash < hash) low = middle + 1; else high = middle - 1;
    }
    return -1;
}

/* Bytes of all the texts one after the other, each with its end. */
static inline uint32_t guest_texts_size(const GuestText* texts, int count) {
    uint32_t size = 0;
    for (int i = 0; i < count; ++i) size += (uint32_t)strlen(texts[i].text) + 1u;
    return size;
}

/* The game shows a movie's subtitles when its language is not English (number 0); in English only in the tutorials, in
 * a layout of their own. sub_00517B30 looks at the movie's name and the game asks for the language right after it:
 * that one answer says "not English" when the texts are in Portuguese. */
typedef struct { int movie; } MovieSubtitles;
static inline void movie_subtitles_movie(MovieSubtitles* s, int translated) { s->movie = translated; }
static inline uint32_t movie_subtitles_language(MovieSubtitles* s, uint32_t language) {
    const int movie = s->movie;
    s->movie = 0;
    return movie && !language ? 1u : language;
}

/* The file of the save and load messages. The game brings one in Brazilian Portuguese that none of its languages asks
 * for. The path is made of these three; `path` is what the game has of it when it asks for the language's name, and
 * `portuguese` says that the texts are in Portuguese and this copy of the game has the file. */
#define MEMCARD_TEXTS "memcard/LOCALE_"
#define MEMCARD_PORTUGUESE "BRAZILIAN_PORTUGUESE"
static inline int memcard_texts_asked(const char* path, int portuguese) { return portuguese && !strcmp(path, MEMCARD_TEXTS); }

/* The movies that sub_00517B30 knows by name: tutorial layout. */
static inline int movie_is_tutorial(const char* name) {
    static const char* const names[] = {"drag_tutorial", "speedtrap_tutorial", "tollbooth_tutorial", "bounty_tutorial", "pursuit_tutorial"};
    for (unsigned i = 0; i < sizeof names / sizeof *names; ++i) if (!strcasecmp(name, names[i])) return 1;
    return 0;
}
