#include "text.h"

#include "style.h"

#include <stddef.h>

// The font is part of the app, so the app needs no other files.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wc23-extensions"
static const unsigned char FONT_FILE[] = {
#embed "assets/NotoSans-Regular.ttf"
};
#pragma clang diagnostic pop

// Codes are the largest text. Everything above TEXT_SIZE is scaled down from this.
#define LARGE_SIZE 100

typedef struct {
    int first;
    int last;
} LetterRange;

static const LetterRange LETTERS[] = {
    {0x0020, 0x007E}, // English
    {0x00A0, 0x024F}, // The rest of Europe and Turkish
    {0x0370, 0x03FF}, // Greek
    {0x0400, 0x052F}, // Russian and its neighbours
    {0x1E00, 0x1EFF}, // Vietnamese
    {0x2010, 0x2026}, // Dashes and quotes
    {0x20AC, 0x20AC}, // Euro
};

#define LETTERS_MAX 2048

// A line is this part of the text size higher than the text.
#define LINE_SPACE_PART 5

static Font small_font; // All letters, for TEXT_SIZE.
static Font large_font; // Only English, for our own headlines and the codes.

// The font keeps space for accents above and below, so its lines are higher than the text size.
static int line_height(int size)
{
    return size + size / LINE_SPACE_PART;
}

// Writes every letter of LETTERS to the list and returns how many there are.
static int list_letters(int letters[LETTERS_MAX])
{
    int count = 0;
    for (size_t i = 0; i < sizeof LETTERS / sizeof LETTERS[0]; i++) {
        for (int letter = LETTERS[i].first; letter <= LETTERS[i].last && count < LETTERS_MAX;
             letter++) {
            letters[count++] = letter;
        }
    }
    return count;
}

void text_load(void)
{
    int letters[LETTERS_MAX];
    int count = list_letters(letters);
    int file_size = (int)sizeof FONT_FILE;
    small_font = LoadFontFromMemory(".ttf", FONT_FILE, file_size, line_height(TEXT_SIZE), letters,
                                    count);
    large_font = LoadFontFromMemory(".ttf", FONT_FILE, file_size, line_height(LARGE_SIZE), NULL, 0);
    GenTextureMipmaps(&large_font.texture);
    SetTextureFilter(large_font.texture, TEXTURE_FILTER_TRILINEAR);
}

void text_unload(void)
{
    UnloadFont(small_font);
    UnloadFont(large_font);
}

static Font font_for(int size)
{
    return size > TEXT_SIZE ? large_font : small_font;
}

void text_draw(const char *text, int x, int y, int size, Color color)
{
    int height = line_height(size);
    int space_above = (height - size) / 2;
    Vector2 position = {(float)x, (float)(y - space_above)};
    DrawTextEx(font_for(size), text, position, (float)height, 0, color);
}

int text_width(const char *text, int size)
{
    return (int)MeasureTextEx(font_for(size), text, (float)line_height(size), 0).x;
}
