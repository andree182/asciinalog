#include <pebble.h>

// ============================================================================
// ASCIInalog Watchface
// Multi-scale ASCII analog watchface with negative-space hands, AAlib quadrant
// pixel-coverage contouring, configurable screen fill (circular vs full rect),
// layout styles (multi-scale semi-grid vs organic collage), and greyscale
// (50% dithered on B&W, light grey on color) complications.
// ============================================================================

#define SUB_N 48
#define SUB_CELLS (SUB_N * SUB_N)
#define MAX_GRID_ROWS 36
#define SETTINGS_PERSIST_KEY 109

typedef struct {
    uint8_t min_char_size;      // 1..4 (default 2)
    uint8_t max_char_size;      // 3..6 (default 5)
    uint8_t big_char_bias;      // 0..100 (default 72)
    uint8_t punct_ratio;        // 0..50 (default 12)
    uint8_t imperfection;       // 0..100 (default 30)
    uint8_t show_date;          // 0 or 1 (default 1)
    uint8_t show_month;         // 0 or 1 (default 1)
    uint8_t show_battery;       // 0 or 1 (default 1)
    uint8_t show_hand_hour;     // 0 or 1 (default 1)
    uint8_t show_hand_minute;   // 0 or 1 (default 1)
    uint8_t invert_colors;      // 0 or 1 (default 0)
    uint8_t fill_mode;          // 0 = Circular Dial, 1 = Full Screen Rectangle
    uint8_t layout_style;       // 0 = Semi-Grid Multi-Scale, 1 = Organic Collage
    uint8_t contrast_mode;      // 0 = White Comp / Grey Noise, 1 = Grey Comp / White Noise, 2 = Uniform
    uint8_t random_colors;      // 0 = Off, 1 = Colorful Noise / White Comps, 2 = Colorful Comps / White Noise
    uint8_t animate_hands;      // 0 = Off, 1 = Animate on activation (12:00->now) & shake (now->12:00->now)
} WatchSettings;

static WatchSettings s_settings;
static Window *s_main_window;
static Layer *s_canvas_layer;
static struct tm s_current_time;

// ============================================================================
// 8x8 BOLD RETRO PIXEL FONT (Active 7x7 in rows 0..6, bits 7..1; 1px spacing)
// ============================================================================

#define GF_DENSE 0x01
#define GF_PUNCT 0x02
#define GF_MICRO 0x04

typedef struct {
    char ch;
    uint8_t flags;
    uint8_t rows[8];
} GlyphDef;

static const GlyphDef s_glyphs[] = {
    // --- Bold Full-Height Digits & Uppercase Letters ---
    { '0', GF_DENSE, { 0x7C, 0xFE, 0xEE, 0xFE, 0xEE, 0xFE, 0x7C, 0x00 } },
    { '1', 0,        { 0x38, 0x78, 0xF8, 0x38, 0x38, 0xFE, 0xFE, 0x00 } },
    { '2', GF_DENSE, { 0x7C, 0xFE, 0x8E, 0x3C, 0x70, 0xFE, 0xFE, 0x00 } },
    { '3', GF_DENSE, { 0xFC, 0xFE, 0x0E, 0x7C, 0x0E, 0xFE, 0xFC, 0x00 } },
    { '4', GF_DENSE, { 0x3C, 0x7C, 0xEC, 0xFE, 0xFE, 0x3C, 0x3C, 0x00 } },
    { '5', GF_DENSE, { 0xFE, 0xFE, 0xE0, 0xFC, 0x0E, 0xFE, 0xFC, 0x00 } },
    { '6', GF_DENSE, { 0x7C, 0xFE, 0xE0, 0xFC, 0xEE, 0xFE, 0x7C, 0x00 } },
    { '7', 0,        { 0xFE, 0xFE, 0x0E, 0x1C, 0x38, 0x70, 0x70, 0x00 } },
    { '8', GF_DENSE, { 0x7C, 0xFE, 0xEE, 0x7C, 0xEE, 0xFE, 0x7C, 0x00 } },
    { '9', GF_DENSE, { 0x7C, 0xFE, 0xEE, 0xFE, 0x0E, 0xFE, 0x7C, 0x00 } },

    { 'A', GF_DENSE, { 0x7C, 0xFE, 0xEE, 0xFE, 0xFE, 0xEE, 0xEE, 0x00 } },
    { 'B', GF_DENSE, { 0xFC, 0xFE, 0xEE, 0xFC, 0xEE, 0xFE, 0xFC, 0x00 } },
    { 'C', 0,        { 0x7E, 0xFE, 0xE0, 0xE0, 0xE0, 0xFE, 0x7E, 0x00 } },
    { 'D', GF_DENSE, { 0xFC, 0xFE, 0xEE, 0xEE, 0xEE, 0xFE, 0xFC, 0x00 } },
    { 'E', GF_DENSE, { 0xFE, 0xFE, 0xE0, 0xFC, 0xE0, 0xFE, 0xFE, 0x00 } },
    { 'F', 0,        { 0xFE, 0xFE, 0xE0, 0xFC, 0xE0, 0xE0, 0xE0, 0x00 } },
    { 'G', GF_DENSE, { 0x7E, 0xFE, 0xE0, 0xEE, 0xEE, 0xFE, 0x7E, 0x00 } },
    { 'H', GF_DENSE, { 0xEE, 0xEE, 0xEE, 0xFE, 0xFE, 0xEE, 0xEE, 0x00 } },
    { 'I', 0,        { 0xFE, 0xFE, 0x38, 0x38, 0x38, 0xFE, 0xFE, 0x00 } },
    { 'J', 0,        { 0x1E, 0x1E, 0x0E, 0x0E, 0xCE, 0xFE, 0x7C, 0x00 } },
    { 'K', GF_DENSE, { 0xEE, 0xF6, 0xFC, 0xF8, 0xFC, 0xF6, 0xEE, 0x00 } },
    { 'L', 0,        { 0xE0, 0xE0, 0xE0, 0xE0, 0xE0, 0xFE, 0xFE, 0x00 } },
    { 'M', GF_DENSE, { 0xC6, 0xEE, 0xFE, 0xFE, 0xD6, 0xC6, 0xC6, 0x00 } },
    { 'N', GF_DENSE, { 0xCE, 0xEE, 0xFE, 0xFE, 0xF6, 0xEE, 0xE6, 0x00 } },
    { 'O', GF_DENSE, { 0x7C, 0xFE, 0xEE, 0xEE, 0xEE, 0xFE, 0x7C, 0x00 } },
    { 'P', GF_DENSE, { 0xFC, 0xFE, 0xEE, 0xFE, 0xFC, 0xE0, 0xE0, 0x00 } },
    { 'Q', GF_DENSE, { 0x7C, 0xFE, 0xEE, 0xEE, 0xF6, 0xFE, 0x7E, 0x00 } },
    { 'R', GF_DENSE, { 0xFC, 0xFE, 0xEE, 0xFC, 0xF8, 0xEE, 0xEE, 0x00 } },
    { 'S', GF_DENSE, { 0x7E, 0xFE, 0xE0, 0x7C, 0x0E, 0xFE, 0xFC, 0x00 } },
    { 'T', 0,        { 0xFE, 0xFE, 0x38, 0x38, 0x38, 0x38, 0x38, 0x00 } },
    { 'U', GF_DENSE, { 0xEE, 0xEE, 0xEE, 0xEE, 0xEE, 0xFE, 0x7C, 0x00 } },
    { 'V', 0,        { 0xC6, 0xC6, 0xC6, 0xEE, 0x7C, 0x38, 0x10, 0x00 } },
    { 'W', GF_DENSE, { 0xC6, 0xD6, 0xD6, 0xFE, 0xFE, 0xEE, 0xC6, 0x00 } },
    { 'X', GF_DENSE, { 0xEE, 0xEE, 0x7C, 0x38, 0x7C, 0xEE, 0xEE, 0x00 } },
    { 'Y', 0,        { 0xC6, 0xEE, 0x7C, 0x38, 0x38, 0x38, 0x38, 0x00 } },
    { 'Z', GF_DENSE, { 0xFE, 0xFE, 0x1C, 0x38, 0x70, 0xFE, 0xFE, 0x00 } },

    // --- Lowercase Letters ---
    { 'a', GF_DENSE, { 0x7C, 0xFE, 0x0E, 0x7E, 0xEE, 0xFE, 0x7E, 0x00 } },
    { 'b', GF_DENSE, { 0xE0, 0xE0, 0xFC, 0xFE, 0xEE, 0xFE, 0xFC, 0x00 } },
    { 'c', 0,        { 0x00, 0x00, 0x7E, 0xE0, 0xE0, 0xE0, 0x7E, 0x00 } },
    { 'd', GF_DENSE, { 0x0E, 0x0E, 0x7E, 0xFE, 0xEE, 0xFE, 0x7E, 0x00 } },
    { 'e', GF_DENSE, { 0x7C, 0xFE, 0xEE, 0xFE, 0xE0, 0xFE, 0x7C, 0x00 } },
    { 'g', GF_DENSE, { 0x7E, 0xFE, 0xEE, 0xFE, 0x7E, 0x0E, 0xFC, 0x00 } },
    { 'h', GF_DENSE, { 0xE0, 0xE0, 0xFC, 0xFE, 0xEE, 0xEE, 0xEE, 0x00 } },
    { 'i', 0,        { 0x38, 0x00, 0x78, 0x38, 0x38, 0x38, 0x7C, 0x00 } },
    { 'j', 0,        { 0x1C, 0x00, 0x3C, 0x1C, 0x1C, 0xDC, 0x78, 0x00 } },
    { 'k', GF_DENSE, { 0xE0, 0xEC, 0xF8, 0xF0, 0xF8, 0xEC, 0xE6, 0x00 } },
    { 'm', GF_DENSE, { 0xEC, 0xFE, 0xFE, 0xD6, 0xD6, 0xD6, 0xD6, 0x00 } },
    { 'n', 0,        { 0x00, 0x00, 0xFC, 0xFE, 0xE6, 0xE6, 0xE6, 0x00 } },
    { 'o', 0,        { 0x00, 0x00, 0x7C, 0xFE, 0xC6, 0xFE, 0x7C, 0x00 } },
    { 'p', GF_DENSE, { 0xFC, 0xFE, 0xEE, 0xFE, 0xFC, 0xE0, 0xE0, 0x00 } },
    { 'q', GF_DENSE, { 0x7E, 0xFE, 0xEE, 0xFE, 0x7E, 0x0E, 0x0E, 0x00 } },
    { 'r', 0,        { 0x00, 0x00, 0xDC, 0xFE, 0xE0, 0xE0, 0xE0, 0x00 } },
    { 's', GF_DENSE, { 0x7E, 0xFE, 0xE0, 0x7C, 0x0E, 0xFE, 0x7C, 0x00 } },
    { 't', 0,        { 0x70, 0x70, 0xFC, 0x70, 0x70, 0x76, 0x3C, 0x00 } },
    { 'u', 0,        { 0x00, 0x00, 0xE6, 0xE6, 0xE6, 0xFE, 0x7E, 0x00 } },
    { 'v', 0,        { 0x00, 0x00, 0xC6, 0xC6, 0xEE, 0x7C, 0x38, 0x00 } },
    { 'w', 0,        { 0x00, 0x00, 0xC6, 0xD6, 0xFE, 0xFE, 0x6C, 0x00 } },
    { 'y', 0,        { 0x00, 0xC6, 0xC6, 0xFE, 0x7E, 0x0E, 0x7C, 0x00 } },
    { 'z', 0,        { 0x00, 0x00, 0xFE, 0x1C, 0x38, 0x70, 0xFE, 0x00 } },

    // --- Bold Symbols ---
    { '*', GF_DENSE | GF_PUNCT, { 0x00, 0xD6, 0x7C, 0xFE, 0x7C, 0xD6, 0x00, 0x00 } },
    { '?', GF_PUNCT,            { 0x7C, 0xFE, 0xC6, 0x1C, 0x38, 0x00, 0x38, 0x00 } },
    { '$', GF_DENSE | GF_PUNCT, { 0x38, 0x7E, 0xF0, 0x7C, 0x1E, 0xFC, 0x38, 0x00 } },
    { '#', GF_DENSE | GF_PUNCT, { 0x6C, 0xFE, 0xFE, 0x6C, 0xFE, 0xFE, 0x6C, 0x00 } },
    { '@', GF_DENSE | GF_PUNCT, { 0x7C, 0xFE, 0xDE, 0xDE, 0xFC, 0xE0, 0x7E, 0x00 } },
    { '+', GF_PUNCT,            { 0x00, 0x38, 0x38, 0xFE, 0x38, 0x38, 0x00, 0x00 } },
    { '(', GF_PUNCT,            { 0x38, 0x70, 0xE0, 0xE0, 0xE0, 0x70, 0x38, 0x00 } },
    { ')', GF_PUNCT,            { 0x38, 0x1C, 0x0E, 0x0E, 0x0E, 0x1C, 0x38, 0x00 } },
    { '[', GF_PUNCT,            { 0xF8, 0xF8, 0xE0, 0xE0, 0xE0, 0xF8, 0xF8, 0x00 } },
    { ']', GF_PUNCT,            { 0x3E, 0x3E, 0x0E, 0x0E, 0x0E, 0x3E, 0x3E, 0x00 } },
    { '>', GF_PUNCT,            { 0xE0, 0x78, 0x1C, 0x0E, 0x1C, 0x78, 0xE0, 0x00 } },
    { '<', GF_PUNCT,            { 0x0E, 0x3C, 0x70, 0xE0, 0x70, 0x3C, 0x0E, 0x00 } },
    { '~', GF_PUNCT,            { 0x76, 0xDC, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 } },
    { '/', GF_PUNCT,            { 0x06, 0x0E, 0x1C, 0x38, 0x70, 0xE0, 0xC0, 0x00 } },
    { '\\',GF_PUNCT,            { 0xC0, 0xE0, 0x70, 0x38, 0x1C, 0x0E, 0x06, 0x00 } },

    // --- Micro Punctuation ---
    { '-', GF_PUNCT | GF_MICRO, { 0x00, 0x00, 0x00, 0xFE, 0xFE, 0x00, 0x00, 0x00 } },
    { '_', GF_PUNCT | GF_MICRO, { 0x00, 0x00, 0x00, 0x00, 0x00, 0xFE, 0xFE, 0x00 } },
    { '.', GF_PUNCT | GF_MICRO, { 0x00, 0x00, 0x00, 0x00, 0x00, 0x38, 0x38, 0x00 } },
    { ',', GF_PUNCT | GF_MICRO, { 0x00, 0x00, 0x00, 0x00, 0x30, 0x30, 0x60, 0x00 } },
    { '\'',GF_PUNCT | GF_MICRO, { 0x38, 0x38, 0x30, 0x00, 0x00, 0x00, 0x00, 0x00 } },
    { ':', GF_PUNCT | GF_MICRO, { 0x00, 0x38, 0x38, 0x00, 0x38, 0x38, 0x00, 0x00 } }
};

#define NUM_GLYPHS ((int)(sizeof(s_glyphs) / sizeof(s_glyphs[0])))

static uint8_t s_glyph_q[NUM_GLYPHS][4];
static uint8_t s_dense_alnum[NUM_GLYPHS];
static int s_num_dense_alnum = 0;
static uint8_t s_dense_punct[16];
static int s_num_dense_punct = 0;

static void init_glyph_tables(void) {
    s_num_dense_alnum = 0;
    s_num_dense_punct = 0;

    for (int i = 0; i < NUM_GLYPHS; i++) {
        uint8_t tl = 0, tr = 0, bl = 0, br = 0;
        for (int r = 0; r < 7; r++) {
            uint8_t row = s_glyphs[i].rows[r];
            for (int c = 0; c < 7; c++) {
                if (row & (1 << (7 - c))) {
                    if (r <= 3 && c <= 3) tl++;
                    if (r <= 3 && c >= 3) tr++;
                    if (r >= 3 && c <= 3) bl++;
                    if (r >= 3 && c >= 3) br++;
                }
            }
        }
        s_glyph_q[i][0] = tl;
        s_glyph_q[i][1] = tr;
        s_glyph_q[i][2] = bl;
        s_glyph_q[i][3] = br;

        if (s_glyphs[i].flags & GF_DENSE) {
            if (s_glyphs[i].flags & GF_PUNCT) {
                if (s_num_dense_punct < 16) {
                    s_dense_punct[s_num_dense_punct++] = (uint8_t)i;
                }
            } else {
                s_dense_alnum[s_num_dense_alnum++] = (uint8_t)i;
            }
        }
    }
}

static int find_glyph_index(char ch) {
    for (int i = 0; i < NUM_GLYPHS; i++) {
        if (s_glyphs[i].ch == ch) return i;
    }
    if (ch >= 'a' && ch <= 'z') {
        char up = (char)(ch - 'a' + 'A');
        for (int i = 0; i < NUM_GLYPHS; i++) {
            if (s_glyphs[i].ch == up) return i;
        }
    }
    return 0;
}

// ============================================================================
// SETTINGS & PERSISTENCE
// ============================================================================

static void set_default_settings(void) {
    s_settings.min_char_size      = 1;
    s_settings.max_char_size      = 6;
    s_settings.big_char_bias      = 60;
    s_settings.punct_ratio        = 10;
    s_settings.imperfection       = 50;
    s_settings.show_date          = 1;  // Day/Word ON
    s_settings.show_month         = 1;  // Month ON
    s_settings.show_battery       = 1;  // Battery ON
    s_settings.show_hand_hour     = 0;  // Hour OFF
    s_settings.show_hand_minute   = 0;  // Min OFF
    s_settings.invert_colors      = 0;  // Invert OFF
#if defined(PBL_ROUND)
    s_settings.fill_mode          = 0;  // Circular Dial on round watches
#else
    s_settings.fill_mode          = 1;  // Full Screen Rectangle on rectangle watches
#endif
    s_settings.layout_style       = 0;  // 0 = Semi-Grid Multi-Scale, 1 = Organic Collage
#if defined(PBL_COLOR)
    s_settings.contrast_mode      = 0;  // 0 = White Comp / Grey Noise, 1 = Grey Comp / White Noise, 2 = Uniform
    s_settings.random_colors      = 1;  // Default on color: colorful noise, white complications
#else
    s_settings.contrast_mode      = 1;  // Default on B&W: mode 1 (grey complications, white noise)
    s_settings.random_colors      = 0;  // Off on B&W
#endif
    s_settings.animate_hands      = 0;  // Animation OFF by default
}

static void clamp_settings(void) {
    if (s_settings.min_char_size < 1) s_settings.min_char_size = 1;
    if (s_settings.min_char_size > 4) s_settings.min_char_size = 4;
    if (s_settings.max_char_size < 3) s_settings.max_char_size = 3;
    if (s_settings.max_char_size > 6) s_settings.max_char_size = 6;
    if (s_settings.min_char_size > s_settings.max_char_size) {
        s_settings.min_char_size = s_settings.max_char_size;
    }
    if (s_settings.big_char_bias > 100) s_settings.big_char_bias = 100;
    if (s_settings.punct_ratio > 50) s_settings.punct_ratio = 50;
    if (s_settings.imperfection > 100) s_settings.imperfection = 100;
    if (s_settings.show_date > 1) s_settings.show_date = 1;
    if (s_settings.show_month > 1) s_settings.show_month = 1;
    if (s_settings.show_battery > 1) s_settings.show_battery = 1;
    if (s_settings.show_hand_hour > 1) s_settings.show_hand_hour = 1;
    if (s_settings.show_hand_minute > 1) s_settings.show_hand_minute = 1;
    if (s_settings.fill_mode > 1) s_settings.fill_mode = 1;
    if (s_settings.layout_style > 1) s_settings.layout_style = 1;
    if (s_settings.contrast_mode > 2) s_settings.contrast_mode = 2;
    if ((s_settings.random_colors & 0x03) > 2) {
        s_settings.random_colors = (uint8_t)((s_settings.random_colors & 0xFC) | 2);
    }
    if (((s_settings.random_colors >> 2) & 0x0F) > 7) {
        s_settings.random_colors = (uint8_t)(s_settings.random_colors & 0x03);
    }
    if (s_settings.animate_hands > 1) s_settings.animate_hands = 1;
#if !defined(PBL_COLOR)
    s_settings.random_colors = 0;
#endif
#if defined(PBL_ROUND)
    s_settings.fill_mode = 0;
#endif
}

static void load_settings(void) {
    set_default_settings();
    if (persist_exists(SETTINGS_PERSIST_KEY)) {
        persist_read_data(SETTINGS_PERSIST_KEY, &s_settings, sizeof(WatchSettings));
        clamp_settings();
    }
}

static void save_settings(void) {
    clamp_settings();
    persist_write_data(SETTINGS_PERSIST_KEY, &s_settings, sizeof(WatchSettings));
}

static int tuple_to_int(const Tuple *t) {
    if (t->type == TUPLE_CSTRING) {
        const char *s = t->value->cstring;
        int val = 0;
        while (*s >= '0' && *s <= '9') {
            val = val * 10 + (*s - '0');
            s++;
        }
        return val;
    }
    if (t->length == 1) return t->value->uint8;
    if (t->length == 2) return t->value->int16;
    return (int)t->value->int32;
}

static void update_accel_subscription(void);

static void inbox_received_callback(DictionaryIterator *iter, void *context) {
    Tuple *t;
    if ((t = dict_find(iter, MESSAGE_KEY_MIN_CHAR_SIZE)))      s_settings.min_char_size      = (uint8_t)tuple_to_int(t);
    if ((t = dict_find(iter, MESSAGE_KEY_MAX_CHAR_SIZE)))      s_settings.max_char_size      = (uint8_t)tuple_to_int(t);
    if ((t = dict_find(iter, MESSAGE_KEY_BIG_CHAR_BIAS)))      s_settings.big_char_bias      = (uint8_t)tuple_to_int(t);
    if ((t = dict_find(iter, MESSAGE_KEY_PUNCT_RATIO)))        s_settings.punct_ratio        = (uint8_t)tuple_to_int(t);
    if ((t = dict_find(iter, MESSAGE_KEY_IMPERFECTION)))       s_settings.imperfection       = (uint8_t)tuple_to_int(t);
    if ((t = dict_find(iter, MESSAGE_KEY_SHOW_DATE)))          s_settings.show_date          = (uint8_t)(tuple_to_int(t) ? 1 : 0);
    if ((t = dict_find(iter, MESSAGE_KEY_SHOW_MONTH)))         s_settings.show_month         = (uint8_t)(tuple_to_int(t) ? 1 : 0);
    if ((t = dict_find(iter, MESSAGE_KEY_SHOW_BATTERY)))       s_settings.show_battery       = (uint8_t)(tuple_to_int(t) ? 1 : 0);
    if ((t = dict_find(iter, MESSAGE_KEY_SHOW_HAND_HOUR)))     s_settings.show_hand_hour     = (uint8_t)(tuple_to_int(t) ? 1 : 0);
    if ((t = dict_find(iter, MESSAGE_KEY_SHOW_HAND_MINUTE)))   s_settings.show_hand_minute   = (uint8_t)(tuple_to_int(t) ? 1 : 0);
    if ((t = dict_find(iter, MESSAGE_KEY_INVERT_COLORS)))      s_settings.invert_colors      = (uint8_t)(tuple_to_int(t) ? 1 : 0);
    if ((t = dict_find(iter, MESSAGE_KEY_FILL_MODE)))          s_settings.fill_mode          = (uint8_t)(tuple_to_int(t) ? 1 : 0);
    if ((t = dict_find(iter, MESSAGE_KEY_LAYOUT_STYLE)))       s_settings.layout_style       = (uint8_t)(tuple_to_int(t) ? 1 : 0);
    if ((t = dict_find(iter, MESSAGE_KEY_CONTRAST_MODE)))      s_settings.contrast_mode      = (uint8_t)tuple_to_int(t);
    if ((t = dict_find(iter, MESSAGE_KEY_RANDOM_COLORS)))      s_settings.random_colors      = (uint8_t)tuple_to_int(t);
    if ((t = dict_find(iter, MESSAGE_KEY_ANIMATE_HANDS)))      s_settings.animate_hands      = (uint8_t)(tuple_to_int(t) ? 1 : 0);

    save_settings();
    update_accel_subscription();
    if (s_canvas_layer) {
        layer_mark_dirty(s_canvas_layer);
    }
}

// ============================================================================
// GEOMETRY & CLOCK HAND CORRIDORS
// ============================================================================

typedef struct {
    int16_t screen_w, screen_h;
    int16_t cx, cy;
    bool is_full_rect;
    int16_t r_dial;
    int32_t r_dial_sq;
    int32_t r_rim_max_sq;
    int32_t r_arbor_sq;

    // Hour hand capsule
    int16_t h_x0, h_y0, h_dx, h_dy;
    int16_t h_len;
    int32_t h_len_sq;
    int32_t h_core_w_sq;
    int32_t h_near_w_sq;

    // Minute hand capsule
    int16_t m_x0, m_y0, m_dx, m_dy;
    int16_t m_len;
    int32_t m_len_sq;
    int32_t m_core_w_sq;
    int32_t m_near_w_sq;
} DialGeometry;

static bool point_in_capsule(int16_t px, int16_t py,
                             int16_t x0, int16_t y0,
                             int16_t dx, int16_t dy,
                             int32_t len_sq, int32_t half_w_sq) {
    int32_t ux = px - x0;
    int32_t uy = py - y0;
    int32_t dot = ux * dx + uy * dy;

    if (dot <= 0) {
        return (ux * ux + uy * uy) < half_w_sq;
    }
    if (dot >= len_sq) {
        int32_t ex = px - (x0 + dx);
        int32_t ey = py - (y0 + dy);
        return (ex * ex + ey * ey) < half_w_sq;
    }
    int32_t cross = dx * uy - dy * ux;
    return ((int64_t)cross * (int64_t)cross) < ((int64_t)half_w_sq * (int64_t)len_sq);
}

static bool is_in_hand_core(const DialGeometry *g, int16_t px, int16_t py) {
    int32_t dx = px - g->cx;
    int32_t dy = py - g->cy;
    if ((dx * dx + dy * dy) < g->r_arbor_sq) {
        return true;
    }
    if (point_in_capsule(px, py, g->h_x0, g->h_y0, g->h_dx, g->h_dy,
                         g->h_len_sq, g->h_core_w_sq)) {
        return true;
    }
    if (point_in_capsule(px, py, g->m_x0, g->m_y0, g->m_dx, g->m_dy,
                         g->m_len_sq, g->m_core_w_sq)) {
        return true;
    }
    return false;
}

static bool is_near_hands(const DialGeometry *g, int16_t px, int16_t py) {
    if (point_in_capsule(px, py, g->h_x0, g->h_y0, g->h_dx, g->h_dy,
                         g->h_len_sq, g->h_near_w_sq)) {
        return true;
    }
    if (point_in_capsule(px, py, g->m_x0, g->m_y0, g->m_dx, g->m_dy,
                         g->m_len_sq, g->m_near_w_sq)) {
        return true;
    }
    return false;
}

static bool is_foreground_point(const DialGeometry *g, int16_t px, int16_t py) {
    if (g->is_full_rect) {
        if (px < 0 || px >= g->screen_w || py < 0 || py >= g->screen_h) {
            return false;
        }
    } else {
        int32_t dx = px - g->cx;
        int32_t dy = py - g->cy;
        if ((dx * dx + dy * dy) > g->r_dial_sq) {
            return false;
        }
    }
    return !is_in_hand_core(g, px, py);
}

static int sample_rect_quadrants(const DialGeometry *g,
                                 int16_t x0, int16_t y0, int16_t w, int16_t h,
                                 uint8_t q_out[4]) {
    q_out[0] = 0;
    q_out[1] = 0;
    q_out[2] = 0;
    q_out[3] = 0;

    for (int sy = 0; sy < 4; sy++) {
        int16_t py = y0 + ((2 * sy + 1) * h) / 8;
        for (int sx = 0; sx < 4; sx++) {
            int16_t px = x0 + ((2 * sx + 1) * w) / 8;
            if (is_foreground_point(g, px, py)) {
                int q_idx = ((sy >= 2) ? 2 : 0) + ((sx >= 2) ? 1 : 0);
                q_out[q_idx] += 3;
            }
        }
    }
    return (int)q_out[0] + (int)q_out[1] + (int)q_out[2] + (int)q_out[3];
}

// Distance from center (cx, cy) to bounding rectangle [4, 4, sw-4, sh-4] along angle
static int16_t ray_to_rect_distance(int16_t cx, int16_t cy, int16_t sw, int16_t sh, int32_t angle) {
    int32_t sin_val = sin_lookup(angle);
    int32_t cos_val = cos_lookup(angle);
    int32_t d_x = 32767, d_y = 32767;

    if (sin_val > 500) {
        d_x = ((int32_t)(sw - 4 - cx) * TRIG_MAX_RATIO) / sin_val;
    } else if (sin_val < -500) {
        d_x = ((int32_t)(cx - 4) * TRIG_MAX_RATIO) / (-sin_val);
    }

    if (cos_val > 500) {
        d_y = ((int32_t)(cy - 4) * TRIG_MAX_RATIO) / cos_val;
    } else if (cos_val < -500) {
        d_y = ((int32_t)(sh - 4 - cy) * TRIG_MAX_RATIO) / (-cos_val);
    }

    int32_t dist = (d_x < d_y) ? d_x : d_y;
    if (dist < 20) dist = 20;
    if (dist > 300) dist = 300;
    return (int16_t)dist;
}

static bool glyph_fits_cleanly(const DialGeometry *g, int glyph_idx,
                               int16_t x0, int16_t y0, int16_t bw, int16_t bh) {
    if (x0 < 0 || y0 < 0 || (x0 + bw) > g->screen_w || (y0 + bh) > g->screen_h) {
        return false;
    }
    const uint8_t *rows = s_glyphs[glyph_idx].rows;
    int total_bits = 0;
    int outside_dial_bits = 0;

    for (int r = 0; r < 7; r++) {
        uint8_t row_bits = rows[r];
        if (!row_bits) continue;
        int16_t py0 = y0 + (r * bh) / 8;
        int16_t py1 = y0 + ((r + 1) * bh) / 8;
        int16_t py_mid = (py0 + py1) / 2;

        for (int c = 0; c < 7; c++) {
            if (row_bits & (1 << (7 - c))) {
                total_bits++;
                int16_t px0 = x0 + (c * bw) / 8;
                int16_t px1 = x0 + ((c + 1) * bw) / 8;
                int16_t px_mid = (px0 + px1) / 2;

                if (is_in_hand_core(g, px_mid, py_mid)) {
                    return false;
                }
                if (bw >= 18 && (is_in_hand_core(g, px0, py0) || is_in_hand_core(g, px1 - 1, py1 - 1))) {
                    return false;
                }

                if (!g->is_full_rect) {
                    int32_t dx = px_mid - g->cx;
                    int32_t dy = py_mid - g->cy;
                    int32_t d2 = dx * dx + dy * dy;
                    if (d2 > g->r_rim_max_sq) {
                        return false;
                    }
                    if (d2 > g->r_dial_sq) {
                        outside_dial_bits++;
                    }
                }
            }
        }
    }
    if (total_bits == 0) return false;
    if (g->is_full_rect) return true;
    return (outside_dial_bits * 9) <= (total_bits * 2);
}

static bool is_rect_completely_free_from_hands(const DialGeometry *g,
                                               int16_t rx, int16_t ry,
                                               int16_t rw, int16_t rh,
                                               int16_t margin) {
    int16_t x0 = rx - margin;
    int16_t y0 = ry - margin;
    int16_t x1 = rx + rw + margin;
    int16_t y1 = ry + rh + margin;

    if (x0 < 0 || y0 < 0 || x1 > g->screen_w || y1 > g->screen_h) {
        return false;
    }

    if (!g->is_full_rect) {
        int16_t corners[4][2] = { {x0, y0}, {x1, y0}, {x0, y1}, {x1, y1} };
        for (int i = 0; i < 4; i++) {
            int32_t dx = corners[i][0] - g->cx;
            int32_t dy = corners[i][1] - g->cy;
            if ((dx * dx + dy * dy) > g->r_dial_sq) {
                return false;
            }
        }
    }

    // Step across date rectangle to ensure hand core NEVER obscures text
    for (int16_t y = y0; y <= y1; y += 3) {
        for (int16_t x = x0; x <= x1; x += 3) {
            if (is_in_hand_core(g, x, y)) {
                return false;
            }
        }
    }
    if (is_in_hand_core(g, x0, y0) || is_in_hand_core(g, x1 - 1, y0) ||
        is_in_hand_core(g, x0, y1 - 1) || is_in_hand_core(g, x1 - 1, y1 - 1) ||
        is_in_hand_core(g, (x0 + x1) / 2, (y0 + y1) / 2)) {
        return false;
    }
    return true;
}

// ============================================================================
// HASHING, AALIB MATCHING & DRAWING
// ============================================================================

static uint32_t fast_hash(int a, int b, int salt) {
    uint32_t h = (uint32_t)(a * 374761393U + b * 668265263U + salt * 1442695041U);
    h = (h ^ (h >> 13)) * 1274126177U;
    return h ^ (h >> 16);
}

static bool subgrid_is_free(const uint64_t occ[], int max_n, int gx, int gy, int gw, int gh) {
    if (gx < 0 || gy < 0 || (gx + gw) > max_n || (gy + gh) > max_n) {
        return false;
    }
    uint64_t mask = (((uint64_t)1 << gw) - 1ULL) << gx;
    for (int y = gy; y < gy + gh; y++) {
        if (occ[y] & mask) return false;
    }
    return true;
}

static void subgrid_occupy(uint64_t occ[], int gx, int gy, int gw, int gh) {
    uint64_t mask = (((uint64_t)1 << gw) - 1ULL) << gx;
    for (int y = gy; y < gy + gh; y++) {
        occ[y] |= mask;
    }
}

static void occupy_organic_glyph_cells(uint64_t occ[], int glyph_idx,
                                       int gx0, int gy0, int gw, int gh) {
    if (glyph_idx < 0 || glyph_idx >= NUM_GLYPHS) return;
    const uint8_t *rows_data = s_glyphs[glyph_idx].rows;
    for (int dy = 0; dy < gh; dy++) {
        int r0 = (dy * 7) / gh;
        int r1 = ((dy + 1) * 7 + gh - 1) / gh;
        if (r1 > 7) r1 = 7;

        for (int dx = 0; dx < gw; dx++) {
            int c0 = (dx * 7) / gw;
            int c1 = ((dx + 1) * 7 + gw - 1) / gw;
            if (c1 > 7) c1 = 7;

            bool has_pixels = false;
            for (int r = r0; r < r1 && !has_pixels; r++) {
                uint8_t row_bits = rows_data[r];
                for (int c = c0; c < c1; c++) {
                    if (row_bits & (1 << (7 - c))) {
                        has_pixels = true;
                        break;
                    }
                }
            }
            if (has_pixels) {
                int gx = gx0 + dx;
                int gy = gy0 + dy;
                if (gx >= 0 && gx < SUB_N && gy >= 0 && gy < SUB_N) {
                    occ[gy] |= ((uint64_t)1 << gx);
                }
            }
        }
    }
}

static int match_contour_glyph(const DialGeometry *geom,
                               const uint8_t q[4], int total_cov,
                               int16_t bx, int16_t by, int16_t bw, int16_t bh,
                               bool allow_punct, bool allow_micro, uint32_t seed) {
    int best_idx = -1;
    int32_t best_err = 0x7FFFFFFF;
    uint32_t jitter_amp = 42U + ((uint32_t)s_settings.imperfection * 2U) / 3U;

    for (int i = 0; i < NUM_GLYPHS; i++) {
        uint8_t flags = s_glyphs[i].flags;
        if ((flags & GF_PUNCT) && !allow_punct) continue;
        if ((flags & GF_MICRO) && !allow_micro) continue;

        int32_t err = 0;
        for (int k = 0; k < 4; k++) {
            int32_t diff = (int32_t)s_glyph_q[i][k] - (int32_t)q[k];
            if (q[k] == 0 && s_glyph_q[i][k] > 1) {
                err += diff * diff * 4;
            } else if (diff > 0) {
                err += diff * diff * 2;
            } else {
                err += (diff * diff * 3) / 2;
            }
        }

        if (total_cov >= 21 && (flags & GF_MICRO)) {
            err += 240;
        }

        err += (int32_t)(fast_hash(i, (int)seed, 31) % jitter_amp);

        if (err < best_err) {
            if (glyph_fits_cleanly(geom, i, bx, by, bw, bh)) {
                best_err = err;
                best_idx = i;
            }
        }
    }
    return best_idx;
}

#if defined(PBL_COLOR)
static const GColor s_light_garbage_colors[] = {
    GColorPastelYellow,
    GColorIcterine,
    GColorMintGreen,
    GColorCeleste,
    GColorBabyBlueEyes,
    GColorRichBrilliantLavender,
    GColorMelon,
    GColorRajah,
    GColorInchworm,
    GColorSpringBud,
    GColorShockingPink,
    GColorBrilliantRose,
    GColorElectricBlue,
    GColorMediumAquamarine,
    GColorTiffanyBlue,
    GColorVeryLightBlue
};
#define NUM_LIGHT_GARBAGE_COLORS ((int)(sizeof(s_light_garbage_colors) / sizeof(s_light_garbage_colors[0])))

static const GColor s_dark_garbage_colors[] = {
    GColorBlack,
    GColorOxfordBlue,
    GColorDukeBlue,
    GColorDarkGreen,
    GColorMidnightGreen,
    GColorCobaltBlue,
    GColorImperialPurple,
    GColorBulgarianRose,
    GColorDarkCandyAppleRed,
    GColorWindsorTan,
    GColorArmyGreen,
    GColorIndigo
};
#define NUM_DARK_GARBAGE_COLORS ((int)(sizeof(s_dark_garbage_colors) / sizeof(s_dark_garbage_colors[0])))

static const GColor s_all_light_colors[] = {
    GColorRed, GColorOrange, GColorYellow, GColorGreen,
    GColorBrightGreen, GColorCyan, GColorVividCerulean, GColorElectricBlue,
    GColorMagenta, GColorShockingPink, GColorRichBrilliantLavender, GColorSunsetOrange,
    GColorChromeYellow, GColorSpringBud, GColorMediumAquamarine, GColorMelon
};
static const GColor s_all_dark_colors[] = {
    GColorDarkCandyAppleRed, GColorBulgarianRose, GColorWindsorTan, GColorDarkGreen,
    GColorMidnightGreen, GColorOxfordBlue, GColorDukeBlue, GColorCobaltBlue,
    GColorImperialPurple, GColorIndigo, GColorJazzberryJam, GColorArmyGreen,
    GColorLimerick, GColorLiberty, GColorBlueMoon, GColorPurple
};
static const GColor s_red_light_colors[] = {
    GColorRed, GColorSunsetOrange, GColorMelon, GColorFolly, GColorOrange, GColorRoseVale
};
static const GColor s_red_dark_colors[] = {
    GColorDarkCandyAppleRed, GColorBulgarianRose, GColorRed, GColorFolly, GColorWindsorTan, GColorJazzberryJam
};
static const GColor s_green_light_colors[] = {
    GColorGreen, GColorBrightGreen, GColorSpringBud, GColorMintGreen, GColorInchworm, GColorKellyGreen
};
static const GColor s_green_dark_colors[] = {
    GColorDarkGreen, GColorMayGreen, GColorKellyGreen, GColorMidnightGreen, GColorJaegerGreen, GColorArmyGreen
};
static const GColor s_blue_light_colors[] = {
    GColorCyan, GColorElectricBlue, GColorPictonBlue, GColorVividCerulean, GColorBabyBlueEyes, GColorCeleste
};
static const GColor s_blue_dark_colors[] = {
    GColorDukeBlue, GColorOxfordBlue, GColorCobaltBlue, GColorBlueMoon, GColorLiberty, GColorBlue
};
static const GColor s_purple_light_colors[] = {
    GColorMagenta, GColorShockingPink, GColorRichBrilliantLavender, GColorLavenderIndigo, GColorPurpureus, GColorBrilliantRose
};
static const GColor s_purple_dark_colors[] = {
    GColorImperialPurple, GColorIndigo, GColorPurple, GColorJazzberryJam, GColorFashionMagenta, GColorBulgarianRose
};
static const GColor s_yellow_light_colors[] = {
    GColorYellow, GColorIcterine, GColorPastelYellow, GColorRajah, GColorChromeYellow, GColorBrass
};
static const GColor s_yellow_dark_colors[] = {
    GColorWindsorTan, GColorLimerick, GColorArmyGreen, GColorBrass, GColorChromeYellow, GColorOrange
};
static const GColor s_bw_light_colors[] = {
    GColorWhite, GColorLightGray, GColorDarkGray, GColorWhite
};
static const GColor s_bw_dark_colors[] = {
    GColorBlack, GColorDarkGray, GColorLightGray, GColorBlack
};

static GColor pick_palette_color(uint32_t seed) {
    uint8_t palette = (s_settings.random_colors >> 2) & 0x0F;
    bool inv = s_settings.invert_colors != 0;
    const GColor *arr;
    int count;
    switch (palette) {
        case 1:
            arr = inv ? s_all_dark_colors : s_all_light_colors;
            count = inv ? (int)(sizeof(s_all_dark_colors) / sizeof(GColor))
                        : (int)(sizeof(s_all_light_colors) / sizeof(GColor));
            break;
        case 2:
            arr = inv ? s_red_dark_colors : s_red_light_colors;
            count = 6;
            break;
        case 3:
            arr = inv ? s_green_dark_colors : s_green_light_colors;
            count = 6;
            break;
        case 4:
            arr = inv ? s_blue_dark_colors : s_blue_light_colors;
            count = 6;
            break;
        case 5:
            arr = inv ? s_purple_dark_colors : s_purple_light_colors;
            count = 6;
            break;
        case 6:
            arr = inv ? s_yellow_dark_colors : s_yellow_light_colors;
            count = 6;
            break;
        case 7:
            arr = inv ? s_bw_dark_colors : s_bw_light_colors;
            count = 4;
            break;
        default: // 0 = Pastel
            arr = inv ? s_dark_garbage_colors : s_light_garbage_colors;
            count = inv ? NUM_DARK_GARBAGE_COLORS : NUM_LIGHT_GARBAGE_COLORS;
            break;
    }
    return arr[seed % count];
}

static GColor get_garbage_color(uint32_t seed, GColor default_fg) {
    uint8_t style = s_settings.random_colors & 0x03;
    if (style == 1) {
        return pick_palette_color(seed >> 3);
    }
    if (style == 2) {
        return default_fg;
    }
    if (s_settings.contrast_mode == 0) {
        return s_settings.invert_colors ? GColorDarkGray : GColorLightGray;
    }
    return default_fg;
}
#else
static inline GColor get_garbage_color(uint32_t seed, GColor default_fg) {
    (void)seed;
    return default_fg;
}
#endif

static void draw_glyph_rows(GContext *ctx, const uint8_t rows[8],
                            int16_t x0, int16_t y0, int16_t box_w, int16_t box_h,
                            bool is_complication, GColor fg_color) {
    if (!rows) return;
    bool dither = false;
#if defined(PBL_COLOR)
    if (is_complication) {
        GColor c;
        uint8_t style = s_settings.random_colors & 0x03;
        if (style == 2) {
            uint32_t seed = (uint32_t)((x0 * 37) ^ (y0 * 53) ^ 0x9e3779b9);
            c = pick_palette_color(seed >> 2);
        } else if (style == 1) {
            c = s_settings.invert_colors ? GColorBlack : GColorWhite;
        } else if (s_settings.contrast_mode == 1) {
            c = s_settings.invert_colors ? GColorDarkGray : GColorLightGray;
        } else {
            c = s_settings.invert_colors ? GColorBlack : GColorWhite;
        }
        graphics_context_set_fill_color(ctx, c);
        graphics_context_set_stroke_color(ctx, c);
    } else {
        graphics_context_set_fill_color(ctx, fg_color);
        graphics_context_set_stroke_color(ctx, fg_color);
    }
#else
    if (is_complication) {
        if (s_settings.contrast_mode == 1) {
            dither = true;
        }
    } else {
        if (s_settings.contrast_mode == 0) {
            dither = true;
        }
    }
    graphics_context_set_fill_color(ctx, fg_color);
    graphics_context_set_stroke_color(ctx, fg_color);
#endif

    for (int r = 0; r < 7; r++) {
        uint8_t row_bits = rows[r];
        if (!row_bits) continue;

        int16_t py0 = y0 + (r * box_h) / 8;
        int16_t py1 = y0 + ((r + 1) * box_h) / 8;
        int16_t rh = py1 - py0;
        if (rh <= 0) rh = 1;

        if (dither) {
            for (int c = 0; c < 7; c++) {
                if (row_bits & (1 << (7 - c))) {
                    int16_t px0 = x0 + (c * box_w) / 8;
                    int16_t px1 = x0 + ((c + 1) * box_w) / 8;
                    int16_t rw = px1 - px0;
                    if (rw <= 0) rw = 1;
                    for (int dy = 0; dy < rh; dy++) {
                        for (int dx = 0; dx < rw; dx++) {
                            if (((px0 + dx + py0 + dy) & 1) == 0) {
                                graphics_draw_pixel(ctx, GPoint(px0 + dx, py0 + dy));
                            }
                        }
                    }
                }
            }
        } else {
            int c = 0;
            while (c < 7) {
                if (row_bits & (1 << (7 - c))) {
                    int c_start = c;
                    while (c < 7 && (row_bits & (1 << (7 - c)))) {
                        c++;
                    }
                    int16_t px0 = x0 + (c_start * box_w) / 8;
                    int16_t px1 = x0 + (c * box_w) / 8;
                    int16_t rw = px1 - px0;
                    if (rw <= 0) rw = 1;
                    graphics_fill_rect(ctx, GRect(px0, py0, rw, rh), 0, GCornerNone);
                } else {
                    c++;
                }
            }
        }
    }
}

static void draw_glyph(GContext *ctx, int glyph_idx,
                       int16_t x0, int16_t y0, int16_t box_w, int16_t box_h,
                       bool is_complication, GColor fg_color) {
    if (glyph_idx < 0 || glyph_idx >= NUM_GLYPHS) return;
    draw_glyph_rows(ctx, s_glyphs[glyph_idx].rows, x0, y0, box_w, box_h, is_complication, fg_color);
}

static void get_battery_glyph_rows(uint8_t rows[8]) {
    BatteryChargeState charge = battery_state_service_peek();
    int pct = charge.charge_percent;
    bool charging = charge.is_charging;

    // Vertical filled rectangle battery:
    // Row 0: terminal cap: 0x38 (..###...)
    // Row 1: top border:   0xFE (.#######)
    // Row 6: bottom border:0xFE (.#######)
    // Rows 2..5: body interior (width 5, bits 1..5)
    rows[0] = 0x38;
    rows[1] = 0xFE;
    rows[6] = 0xFE;
    rows[7] = 0x00;

    int filled_rows = (pct + 12) / 25; // 0..4
    if (filled_rows > 4) filled_rows = 4;
    if (filled_rows < 1 && pct > 0) filled_rows = 1;

    for (int r = 2; r <= 5; r++) {
        int dist_from_bottom = 5 - r;
        if (dist_from_bottom < filled_rows) {
            rows[r] = 0xFE; // Solid filled rectangle row
        } else {
            rows[r] = 0x82; // Hollow casing (.#.....#)
        }
    }
    if (charging) {
        rows[3] = 0xBA;
        rows[4] = 0x92;
    }
}

static const char * const s_day_names[7] = {
    "SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"
};

static const char * const s_month_names[12] = {
    "JAN", "FEB", "MAR", "APR", "MAY", "JUN",
    "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"
};

// ============================================================================
// LAYOUT 0: MULTI-SCALE QUADTREE SEMI-GRID
// Clean grid alignment like our original semi-grid, PLUS large 4x4 (32px),
// 3x3 (24px), and 2x2 (16px) hero blocks that automatically subdivide down to
// 1x1 (8px) around the clock hands so hands ALWAYS stay razor-sharp & visible!
// ============================================================================

static bool grid_rect_free(const uint32_t occ[], int cols, int rows,
                           int gx, int gy, int gw, int gh) {
    if (gx < 0 || gy < 0 || (gx + gw) > cols || (gy + gh) > rows) {
        return false;
    }
    uint32_t mask = ((1U << gw) - 1U) << gx;
    for (int y = gy; y < gy + gh; y++) {
        if (occ[y] & mask) return false;
    }
    return true;
}

static void grid_rect_occupy(uint32_t occ[], int gx, int gy, int gw, int gh) {
    uint32_t mask = ((1U << gw) - 1U) << gx;
    for (int y = gy; y < gy + gh; y++) {
        occ[y] |= mask;
    }
}


static bool try_place_grid_word(GContext *ctx, const DialGeometry *geom,
                                uint32_t occ[], int cols, int rows,
                                int16_t origin_x, int16_t origin_y,
                                int16_t cell_w, int16_t cell_h,
                                const char *word, int word_len,
                                int gx0, int gy0, int dw, int dh,
                                GColor fg_color) {
    if (gx0 < 0 || gy0 < 0 || (gx0 + word_len * dw) > cols || (gy0 + dh) > rows) {
        return false;
    }
    int16_t full_w = word_len * dw * cell_w;
    int16_t full_h = dh * cell_h;
    int16_t rx0 = origin_x + gx0 * cell_w;
    int16_t ry0 = origin_y + gy0 * cell_h;

    if (!is_rect_completely_free_from_hands(geom, rx0, ry0, full_w, full_h, 1)) {
        return false;
    }

    for (int i = 0; i < word_len; i++) {
        int gx = gx0 + i * dw;
        if (!grid_rect_free(occ, cols, rows, gx, gy0, dw, dh)) {
            return false;
        }
    }

    int16_t bw = dw * cell_w;
    int16_t bh = dh * cell_h;
    for (int i = 0; i < word_len; i++) {
        int gx = gx0 + i * dw;
        int16_t bx = origin_x + gx * cell_w;
        int16_t by = origin_y + gy0 * cell_h;
        int g_idx = find_glyph_index(word[i]);
        draw_glyph(ctx, g_idx, bx, by, bw, bh, true, fg_color);
        grid_rect_occupy(occ, gx, gy0, dw, dh);
    }
    return true;
}

static bool try_place_grid_word_search(GContext *ctx, const DialGeometry *geom,
                                       uint32_t occ[], int cols, int rows,
                                       int16_t origin_x, int16_t origin_y,
                                       int16_t cell_w, int16_t cell_h,
                                       const char *word, int word_len,
                                       int dw, int dh, GColor fg_color) {
    int total_w = word_len * dw;
    if (total_w > cols || dh > rows) return false;

    static const int row_order[12] = { 65, 25, 55, 35, 75, 18, 45, 82, 12, 50, 88, 8 };
    for (int ro = 0; ro < 12; ro++) {
        int gy = (rows * row_order[ro]) / 100;
        if (gy < 0) gy = 0;
        if (gy + dh > rows) gy = rows - dh;

        int mid_gx = (cols - total_w) / 2;
        for (int gx = mid_gx; gx <= cols - total_w; gx++) {
            if (try_place_grid_word(ctx, geom, occ, cols, rows,
                                    origin_x, origin_y, cell_w, cell_h,
                                    word, word_len, gx, gy, dw, dh, fg_color)) {
                return true;
            }
        }
        for (int gx = mid_gx - 1; gx >= 0; gx--) {
            if (try_place_grid_word(ctx, geom, occ, cols, rows,
                                    origin_x, origin_y, cell_w, cell_h,
                                    word, word_len, gx, gy, dw, dh, fg_color)) {
                return true;
            }
        }
    }
    return false;
}

static bool try_place_grid_stacked_date(GContext *ctx, const DialGeometry *geom,
                                        uint32_t occ[], int cols, int rows,
                                        int16_t origin_x, int16_t origin_y,
                                        int16_t cell_w, int16_t cell_h,
                                        const char *day_str, const char *num_str,
                                        int gx0, int gy0, int dw, int dh,
                                        GColor fg_color) {
    if (gx0 < 0 || gy0 < 0 || (gx0 + 3 * dw) > cols || (gy0 + 2 * dh) > rows) {
        return false;
    }
    int16_t full_w = 3 * dw * cell_w;
    int16_t full_h = 2 * dh * cell_h;
    int16_t rx0 = origin_x + gx0 * cell_w;
    int16_t ry0 = origin_y + gy0 * cell_h;

    if (!is_rect_completely_free_from_hands(geom, rx0, ry0, full_w, full_h, 1)) {
        return false;
    }

    int num_gx0 = gx0 + (dw / 2);
    for (int i = 0; i < 3; i++) {
        int gx = gx0 + i * dw;
        if (!grid_rect_free(occ, cols, rows, gx, gy0, dw, dh)) return false;
    }
    for (int i = 0; i < 2; i++) {
        int gx = num_gx0 + i * dw;
        int gy = gy0 + dh;
        if (!grid_rect_free(occ, cols, rows, gx, gy, dw, dh)) return false;
    }

    int16_t bw = dw * cell_w;
    int16_t bh = dh * cell_h;
    for (int i = 0; i < 3; i++) {
        int gx = gx0 + i * dw;
        draw_glyph(ctx, find_glyph_index(day_str[i]),
                   origin_x + gx * cell_w, origin_y + gy0 * cell_h,
                   bw, bh, true, fg_color);
        grid_rect_occupy(occ, gx, gy0, dw, dh);
    }
    for (int i = 0; i < 2; i++) {
        int gx = num_gx0 + i * dw;
        int gy = gy0 + dh;
        draw_glyph(ctx, find_glyph_index(num_str[i]),
                   origin_x + gx * cell_w, origin_y + gy * cell_h,
                   bw, bh, true, fg_color);
        grid_rect_occupy(occ, gx, gy, dw, dh);
    }
    return true;
}

static bool try_place_stacked_search(GContext *ctx, const DialGeometry *geom,
                                     uint32_t occ[], int cols, int rows,
                                     int16_t origin_x, int16_t origin_y,
                                     int16_t cell_w, int16_t cell_h,
                                     const char *day_str, const char *num_str,
                                     int dw, int dh, GColor fg_color) {
    int total_w = 3 * dw;
    int total_h = 2 * dh;
    if (total_w > cols || total_h > rows) return false;

    static const int row_order[12] = { 60, 25, 50, 35, 70, 18, 42, 80, 12, 65, 85, 8 };
    for (int ro = 0; ro < 12; ro++) {
        int gy = (rows * row_order[ro]) / 100;
        if (gy < 0) gy = 0;
        if (gy + total_h > rows) gy = rows - total_h;

        for (int gx = 0; gx <= cols - total_w; gx++) {
            if (try_place_grid_stacked_date(ctx, geom, occ, cols, rows,
                                            origin_x, origin_y, cell_w, cell_h,
                                            day_str, num_str, gx, gy, dw, dh, fg_color)) {
                return true;
            }
        }
    }
    return false;
}

static bool try_place_battery_search(GContext *ctx, const DialGeometry *geom,
                                     uint32_t occ[], int cols, int rows,
                                     int16_t origin_x, int16_t origin_y,
                                     int16_t cell_w, int16_t cell_h,
                                     int bw_cells, int bh_cells,
                                     GColor fg_color) {
    uint8_t batt_rows[8];
    get_battery_glyph_rows(batt_rows);

    static const int row_order[10] = { 15, 78, 25, 68, 38, 55, 10, 85, 48, 5 };
    for (int ro = 0; ro < 10; ro++) {
        int gy = (rows * row_order[ro]) / 100;
        if (gy < 0) gy = 0;
        if (gy + bh_cells > rows) gy = rows - bh_cells;

        for (int gx = cols - bw_cells; gx >= 0; gx--) {
            if (grid_rect_free(occ, cols, rows, gx, gy, bw_cells, bh_cells)) {
                int16_t bx = origin_x + gx * cell_w;
                int16_t by = origin_y + gy * cell_h;
                int16_t bw = bw_cells * cell_w;
                int16_t bh = bh_cells * cell_h;
                if (is_rect_completely_free_from_hands(geom, bx, by, bw, bh, 1)) {
                    draw_glyph_rows(ctx, batt_rows, bx, by, bw, bh, true, fg_color);
                    grid_rect_occupy(occ, gx, gy, bw_cells, bh_cells);
                    return true;
                }
            }
        }
    }
    return false;
}

static void place_hand_tip_digits(GContext *ctx, const DialGeometry *geom,
                                  uint32_t occ[], int cols, int rows,
                                  int16_t origin_x, int16_t origin_y,
                                  int16_t cell_w, int16_t cell_h,
                                  const char *str, int str_len,
                                  int16_t hand_dx, int16_t hand_dy, int16_t hand_len,
                                  GColor fg_color) {
    if (hand_len <= 0) return;
    int16_t tip_x = geom->cx + hand_dx;
    int16_t tip_y = geom->cy + hand_dy;

    int32_t ux = ((int32_t)hand_dx * 100) / hand_len;
    int32_t uy = ((int32_t)hand_dy * 100) / hand_len;
    int32_t nx = -uy;
    int32_t ny = ux;

    int16_t hand_core = (geom->screen_w * 46) / 1000;
    if (hand_core < 6) hand_core = 6;

    for (int size_try = 0; size_try < 3; size_try++) {
        int dw = (size_try == 0) ? 2 : 1;
        int dh = (size_try == 2) ? 1 : 2;
        int total_w_cells = str_len * dw;
        int total_h_cells = dh;
        int16_t bw_px = total_w_cells * cell_w;
        int16_t bh_px = total_h_cells * cell_h;

        int16_t cands[16][2];
        int num_cands = 0;

        int16_t fwd_dist = cell_h * 2;
        int16_t half_proj = (int16_t)((bw_px * (nx < 0 ? -nx : nx) + bh_px * (ny < 0 ? -ny : ny)) / 200);
        int16_t side_dist = hand_core + half_proj + 3;
        if (side_dist < cell_w * 3) side_dist = cell_w * 3;

        // On round dials the minute tip can extend past r_dial, so anchor flanking candidates inside r_dial
        int16_t base_len = hand_len;
        if (!geom->is_full_rect) {
            int16_t max_r = geom->r_dial - half_proj - 4;
            if (base_len > max_r) base_len = max_r;
        }
        int16_t anchor_x = geom->cx + (int16_t)((ux * base_len) / 100);
        int16_t anchor_y = geom->cy + (int16_t)((uy * base_len) / 100);

        // 1. Ahead of tip
        cands[num_cands][0] = tip_x + (int16_t)((ux * fwd_dist) / 100);
        cands[num_cands][1] = tip_y + (int16_t)((uy * fwd_dist) / 100);
        num_cands++;

        // 2. Sideways right / left of tip
        cands[num_cands][0] = tip_x + (int16_t)((nx * side_dist) / 100);
        cands[num_cands][1] = tip_y + (int16_t)((ny * side_dist) / 100);
        num_cands++;

        cands[num_cands][0] = tip_x - (int16_t)((nx * side_dist) / 100);
        cands[num_cands][1] = tip_y - (int16_t)((ny * side_dist) / 100);
        num_cands++;

        // 3. Flanking back right / left along hand shaft (stepped inward to fit round rims & tight corners)
        for (int back = 0; back < 4 && num_cands + 2 <= 16; back++) {
            int16_t pull = (int16_t)(back * (bh_px > cell_h * 2 ? bh_px : cell_h * 2));
            int16_t px = anchor_x - (int16_t)((ux * pull) / 100);
            int16_t py = anchor_y - (int16_t)((uy * pull) / 100);
            cands[num_cands][0] = px + (int16_t)((nx * side_dist) / 100);
            cands[num_cands][1] = py + (int16_t)((ny * side_dist) / 100);
            num_cands++;
            cands[num_cands][0] = px - (int16_t)((nx * side_dist) / 100);
            cands[num_cands][1] = py - (int16_t)((ny * side_dist) / 100);
            num_cands++;
        }

        // 4. Above / Below / Left / Right
        cands[num_cands][0] = tip_x; cands[num_cands][1] = tip_y - bh_px - 2; num_cands++;
        cands[num_cands][0] = tip_x; cands[num_cands][1] = tip_y + 2; num_cands++;
        cands[num_cands][0] = tip_x + 2; cands[num_cands][1] = tip_y - bh_px / 2; num_cands++;
        cands[num_cands][0] = tip_x - bw_px - 2; cands[num_cands][1] = tip_y - bh_px / 2; num_cands++;

        for (int c = 0; c < num_cands; c++) {
            int16_t cx = cands[c][0];
            int16_t cy = cands[c][1];
            int gx = (cx - origin_x) / cell_w - total_w_cells / 2;
            int gy = (cy - origin_y) / cell_h - total_h_cells / 2;
            if (gx < 0) gx = 0;
            if (gy < 0) gy = 0;
            if (gx + total_w_cells > cols) gx = cols - total_w_cells;
            if (gy + total_h_cells > rows) gy = rows - total_h_cells;

            int16_t rx = origin_x + gx * cell_w;
            int16_t ry = origin_y + gy * cell_h;

            if (grid_rect_free(occ, cols, rows, gx, gy, total_w_cells, total_h_cells) &&
                is_rect_completely_free_from_hands(geom, rx, ry, bw_px, bh_px, 1)) {
                for (int i = 0; i < str_len; i++) {
                    int cgx = gx + i * dw;
                    draw_glyph(ctx, find_glyph_index(str[i]),
                               origin_x + cgx * cell_w, origin_y + gy * cell_h,
                               dw * cell_w, dh * cell_h, true, fg_color);
                    grid_rect_occupy(occ, cgx, gy, dw, dh);
                }
                return;
            }
        }
    }
}

static void render_semi_grid(Layer *layer, GContext *ctx, const DialGeometry *geom, GColor fg_color) {
    GRect bounds = layer_get_bounds(layer);
    int16_t min_dim = (bounds.size.w < bounds.size.h) ? bounds.size.w : bounds.size.h;
    int16_t cell_w = min_dim / 25; // 8px on Emery, 6px on 144x168, 10px on Gabbro
    if (cell_w < 6) cell_w = 6;
    int16_t cell_h = cell_w + 1;   // Slight portrait aspect ratio (8x9 on Emery, 6x7 on 144x168)

    int cols = geom->is_full_rect ? ((bounds.size.w - 4) / cell_w) : ((min_dim - 6) / cell_w);
    int rows = geom->is_full_rect ? ((bounds.size.h - 4) / cell_h) : ((min_dim - 6) / cell_h);
    if (cols > 30) cols = 30;
    if (rows > MAX_GRID_ROWS) rows = MAX_GRID_ROWS;

    int16_t origin_x = (bounds.size.w - cols * cell_w) / 2;
    int16_t origin_y = (bounds.size.h - rows * cell_h) / 2;

    uint32_t occ[MAX_GRID_ROWS];
    for (int r = 0; r < rows; r++) occ[r] = 0U;

    int minute_salt = s_current_time.tm_hour * 60 + s_current_time.tm_min;

    // 1. Atomic Complication Word (e.g. "SAT-31")
    // Tries larger banners first; progressively falls back to smaller/stacked fonts to guarantee fit without ever clipping or hiding under hands!
    if (s_settings.show_date) {
        char date_word[10];
        char num_word[4];
        int wday = (s_current_time.tm_wday >= 0 && s_current_time.tm_wday < 7)
                   ? s_current_time.tm_wday : 0;
        snprintf(date_word, sizeof(date_word), "%s-%02d", s_day_names[wday], s_current_time.tm_mday);
        snprintf(num_word, sizeof(num_word), "%02d", s_current_time.tm_mday);
        bool placed = false;

        // Try large banner (3x3)
        if (s_settings.max_char_size >= 5 && cols >= 20) {
            placed = try_place_grid_word_search(ctx, geom, occ, cols, rows,
                                                origin_x, origin_y, cell_w, cell_h,
                                                date_word, 6, 3, 3, fg_color);
        }
        // Try medium banner (2x3)
        if (!placed && s_settings.max_char_size >= 4) {
            placed = try_place_grid_word_search(ctx, geom, occ, cols, rows,
                                                origin_x, origin_y, cell_w, cell_h,
                                                date_word, 6, 2, 3, fg_color);
        }
        // Try standard banner (2x2)
        if (!placed) {
            placed = try_place_grid_word_search(ctx, geom, occ, cols, rows,
                                                origin_x, origin_y, cell_w, cell_h,
                                                date_word, 6, 2, 2, fg_color);
        }
        // Try stacked badge (2x2)
        if (!placed) {
            placed = try_place_stacked_search(ctx, geom, occ, cols, rows,
                                              origin_x, origin_y, cell_w, cell_h,
                                              s_day_names[wday], num_word, 2, 2, fg_color);
        }
        // Try compact banner (1x2)
        if (!placed) {
            placed = try_place_grid_word_search(ctx, geom, occ, cols, rows,
                                                origin_x, origin_y, cell_w, cell_h,
                                                date_word, 6, 1, 2, fg_color);
        }
        // Try compact stacked badge (1x2)
        if (!placed) {
            placed = try_place_stacked_search(ctx, geom, occ, cols, rows,
                                              origin_x, origin_y, cell_w, cell_h,
                                              s_day_names[wday], num_word, 1, 2, fg_color);
        }
        // Try micro stacked badge (1x1)
        if (!placed) {
            placed = try_place_stacked_search(ctx, geom, occ, cols, rows,
                                              origin_x, origin_y, cell_w, cell_h,
                                              s_day_names[wday], num_word, 1, 1, fg_color);
        }
    }

    // 1b. Month Complication (e.g. "NOV")
    if (s_settings.show_month) {
        int mon = (s_current_time.tm_mon >= 0 && s_current_time.tm_mon < 12)
                  ? s_current_time.tm_mon : 0;
        const char *month_str = s_month_names[mon];
        bool placed_mon = try_place_grid_word_search(ctx, geom, occ, cols, rows,
                                                     origin_x, origin_y, cell_w, cell_h,
                                                     month_str, 3, 2, 2, fg_color);
        if (!placed_mon) {
            placed_mon = try_place_grid_word_search(ctx, geom, occ, cols, rows,
                                                     origin_x, origin_y, cell_w, cell_h,
                                                     month_str, 3, 1, 2, fg_color);
        }
        if (!placed_mon) {
            placed_mon = try_place_grid_word_search(ctx, geom, occ, cols, rows,
                                                     origin_x, origin_y, cell_w, cell_h,
                                                     month_str, 3, 1, 1, fg_color);
        }
    }

    // 1c. Battery Complication (Single character filled rectangle)
    if (s_settings.show_battery) {
        bool placed_batt = try_place_battery_search(ctx, geom, occ, cols, rows,
                                                    origin_x, origin_y, cell_w, cell_h,
                                                    2, 2, fg_color);
        if (!placed_batt) {
            placed_batt = try_place_battery_search(ctx, geom, occ, cols, rows,
                                                    origin_x, origin_y, cell_w, cell_h,
                                                    1, 1, fg_color);
        }
    }

    // 1d. Hour Digits at Analog Hand Tip (Placed nearby outside hand corridor, never covering the hand tip)
    if (s_settings.show_hand_hour) {
        int h_val = clock_is_24h_style() ? s_current_time.tm_hour : (s_current_time.tm_hour % 12);
        if (!clock_is_24h_style() && h_val == 0) h_val = 12;
        char h_str[4];
        snprintf(h_str, sizeof(h_str), "%d", h_val);
        place_hand_tip_digits(ctx, geom, occ, cols, rows, origin_x, origin_y, cell_w, cell_h,
                              h_str, strlen(h_str), geom->h_dx, geom->h_dy, geom->h_len, fg_color);
    }

    // 1e. Minute Digits at Analog Hand Tip (Placed nearby outside hand corridor, never covering the hand tip)
    if (s_settings.show_hand_minute) {
        char m_str[4];
        snprintf(m_str, sizeof(m_str), "%02d", s_current_time.tm_min);
        place_hand_tip_digits(ctx, geom, occ, cols, rows, origin_x, origin_y, cell_w, cell_h,
                              m_str, 2, geom->m_dx, geom->m_dy, geom->m_len, fg_color);
    }

    // 2. Multi-Scale Hero & Medium Grid Blocks (5x5, 4x4, 3x3, 2x2 cells)
    int min_bs = (int)s_settings.min_char_size; // 1..4
    if (min_bs < 1) min_bs = 1;
    if (min_bs > 4) min_bs = 4;
    int max_bs = (int)s_settings.max_char_size - 1; // 3..6 -> 2..5
    if (max_bs < min_bs) max_bs = min_bs;
    if (max_bs > 5) max_bs = 5;

    int loop_min_bs = (min_bs > 1) ? min_bs : 2;
    for (int bs = max_bs; bs >= loop_min_bs; bs--) {
        int accept_pct;
        if (s_settings.big_char_bias >= 100) {
            accept_pct = 100;
        } else {
            accept_pct = 15 + (s_settings.big_char_bias * 85) / 100;
        }

        // When imperfection == 0, maintain clean recursive matrix alignment
        int step_y = (s_settings.imperfection == 0) ? bs : 1;
        int step_x = (s_settings.imperfection == 0) ? bs : 1;

        for (int gy = 0; gy <= rows - bs; gy += step_y) {
            for (int gx = 0; gx <= cols - bs; gx += step_x) {
                if (!grid_rect_free(occ, cols, rows, gx, gy, bs, bs)) {
                    continue;
                }
                uint32_t h = fast_hash(gx, gy, bs * 37 + (minute_salt / 15));
                if (accept_pct < 100 && (int)(h % 100) >= accept_pct) {
                    continue;
                }

                int16_t bx = origin_x + gx * cell_w;
                int16_t by = origin_y + gy * cell_h;
                int16_t bw = bs * cell_w;
                int16_t bh = bs * cell_h;

                uint8_t q[4];
                int total_cov = sample_rect_quadrants(geom, bx, by, bw, bh, q);
                if (total_cov < 45) {
                    continue;
                }

                bool allow_punct = ((int)((h >> 8) % 100) < (int)s_settings.punct_ratio);
                int g_idx = (allow_punct && s_num_dense_punct > 0)
                            ? s_dense_punct[(h >> 12) % s_num_dense_punct]
                            : s_dense_alnum[(h >> 12) % s_num_dense_alnum];

                if (glyph_fits_cleanly(geom, g_idx, bx, by, bw, bh)) {
                    draw_glyph(ctx, g_idx, bx, by, bw, bh, false, get_garbage_color(h, fg_color));
                    grid_rect_occupy(occ, gx, gy, bs, bs);
                }
            }
        }
    }

    // 3. Base Level Pass: Fill remaining free cells with characters for near-100% full coverage
    for (int gy = 0; gy < rows; gy++) {
        for (int gx = 0; gx < cols; gx++) {
            if (!grid_rect_free(occ, cols, rows, gx, gy, 1, 1)) {
                continue;
            }

            int16_t bx = origin_x + gx * cell_w;
            int16_t by = origin_y + gy * cell_h;
            uint8_t q[4];
            int total_cov = sample_rect_quadrants(geom, bx, by, cell_w, cell_h, q);
            if (total_cov == 0) {
                continue;
            }

            uint32_t h = fast_hash(gx, gy, minute_salt + 97);
            int16_t mid_x = bx + cell_w / 2;
            int16_t mid_y = by + cell_h / 2;
            bool near_hand = is_near_hands(geom, mid_x, mid_y);

            // If user requested min character size > 1, do NOT fill open interior spaces with 1x1!
            if (min_bs > 1 && total_cov >= 45 && !near_hand) {
                continue;
            }

            // On outer circle rim, skip minor slivers ONLY IF imperfection > 0
            if (!geom->is_full_rect && !near_hand && total_cov < 27) {
                if (s_settings.imperfection > 0) {
                    int skip_pct = (total_cov <= 15) ? ((int)s_settings.imperfection + 25)
                                                     : ((int)s_settings.imperfection / 2);
                    if ((int)((h >> 16) % 100) < skip_pct) {
                        continue;
                    }
                }
            }

            bool allow_punct = ((int)((h >> 8) % 100) < (int)s_settings.punct_ratio);
            bool allow_micro = allow_punct && (total_cov <= 18) && ((h & 0x3) == 0);

            int g_idx = -1;
            if (total_cov >= 45) {
                int cand = (allow_punct && s_num_dense_punct > 0)
                           ? s_dense_punct[(h >> 12) % s_num_dense_punct]
                           : s_dense_alnum[(h >> 12) % s_num_dense_alnum];
                if (glyph_fits_cleanly(geom, cand, bx, by, cell_w, cell_h)) {
                    g_idx = cand;
                } else {
                    for (int t = 1; t <= 10 && g_idx < 0; t++) {
                        int alt = s_dense_alnum[(h + t * 11) % s_num_dense_alnum];
                        if (glyph_fits_cleanly(geom, alt, bx, by, cell_w, cell_h)) {
                            g_idx = alt;
                        }
                    }
                }
            }
            if (g_idx < 0) {
                g_idx = match_contour_glyph(geom, q, total_cov,
                                            bx, by, cell_w, cell_h,
                                            allow_punct, allow_micro, h);
                if (g_idx < 0 && s_settings.punct_ratio > 0) {
                    g_idx = match_contour_glyph(geom, q, total_cov,
                                                bx, by, cell_w, cell_h,
                                                true, total_cov <= 15, h);
                }
            }
            if (g_idx < 0 && total_cov >= 20) {
                for (int t = 0; t < NUM_GLYPHS && g_idx < 0; t++) {
                    if (glyph_fits_cleanly(geom, t, bx, by, cell_w, cell_h)) {
                        g_idx = t;
                    }
                }
            }

            if (g_idx >= 0) {
                draw_glyph(ctx, g_idx, bx, by, cell_w, cell_h, false, get_garbage_color(h, fg_color));
                grid_rect_occupy(occ, gx, gy, 1, 1);
            }
        }
    }
}

// ============================================================================
// LAYOUT 1: ORGANIC COLLAGE (Scattered 48x48 Sub-grid Multi-Scale Packing)
// ============================================================================

static const uint8_t LVL_W[7] = { 0,  2,  3,  4,  6,  8, 10 };
static const uint8_t LVL_H[7] = { 0,  3,  4,  5,  7, 10, 12 };
static const uint16_t LVL_STRIDE[7] = { 1, 733, 1229, 977, 1619, 1397, 1511 };

static bool try_place_organic_word(GContext *ctx, const DialGeometry *geom,
                                   uint64_t occ[], int16_t origin_x, int16_t origin_y,
                                   int16_t span_x, int16_t span_y,
                                   const char *word, int word_len,
                                   int gx0, int gy0, int dw, int dh,
                                   int minute_salt, GColor fg_color) {
    if (gx0 < 0 || gy0 < 0 || (gx0 + word_len * dw) > SUB_N || (gy0 + dh) > SUB_N) {
        return false;
    }
    int16_t rx0 = origin_x + (gx0 * span_x) / SUB_N;
    int16_t ry0 = origin_y + (gy0 * span_y) / SUB_N;
    int16_t full_w = origin_x + ((gx0 + word_len * dw) * span_x) / SUB_N - rx0;
    int16_t full_h = origin_y + ((gy0 + dh) * span_y) / SUB_N - ry0;
    if (!is_rect_completely_free_from_hands(geom, rx0, ry0, full_w, full_h, 3)) {
        return false;
    }

    int gy_arr[8];
    for (int i = 0; i < word_len; i++) {
        int gx = gx0 + i * dw;
        int jitter = (s_settings.imperfection >= 25)
                     ? ((int)(fast_hash(i, minute_salt, 7) % 3) - 1) : 0;
        int gy = gy0 + jitter;
        if (gy < 0 || (gy + dh) > SUB_N) gy = gy0;

        int g_idx = find_glyph_index(word[i]);
        int16_t bx = origin_x + (gx * span_x) / SUB_N;
        int16_t bw = origin_x + ((gx + dw) * span_x) / SUB_N - bx;
        int16_t by = origin_y + (gy * span_y) / SUB_N;
        int16_t bh = origin_y + ((gy + dh) * span_y) / SUB_N - by;
        uint8_t q[4];

        if (!subgrid_is_free(occ, SUB_N, gx, gy, dw, dh) ||
            sample_rect_quadrants(geom, bx, by, bw, bh, q) < 45 ||
            !glyph_fits_cleanly(geom, g_idx, bx, by, bw, bh)) {
            if (gy == gy0) return false;
            gy = gy0;
            by = origin_y + (gy * span_y) / SUB_N;
            bh = origin_y + ((gy + dh) * span_y) / SUB_N - by;
            if (!subgrid_is_free(occ, SUB_N, gx, gy, dw, dh) ||
                sample_rect_quadrants(geom, bx, by, bw, bh, q) < 45 ||
                !glyph_fits_cleanly(geom, g_idx, bx, by, bw, bh)) {
                return false;
            }
        }
        gy_arr[i] = gy;
    }

    for (int i = 0; i < word_len; i++) {
        int gx = gx0 + i * dw;
        int gy = gy_arr[i];
        int g_idx = find_glyph_index(word[i]);
        int16_t bx = origin_x + (gx * span_x) / SUB_N;
        int16_t bw = origin_x + ((gx + dw) * span_x) / SUB_N - bx;
        int16_t by = origin_y + (gy * span_y) / SUB_N;
        int16_t bh = origin_y + ((gy + dh) * span_y) / SUB_N - by;
        draw_glyph(ctx, g_idx, bx, by, bw, bh, true, fg_color);
        subgrid_occupy(occ, gx, gy, dw, dh);
    }
    return true;
}

static void place_organic_tip_digits(GContext *ctx, const DialGeometry *geom,
                                     uint64_t occ[], int16_t origin_x, int16_t origin_y,
                                     int16_t span_x, int16_t span_y,
                                     const char *str, int str_len,
                                     int16_t hand_dx, int16_t hand_dy, int16_t hand_len,
                                     GColor fg_color) {
    if (hand_len <= 0) return;
    int16_t tip_x = geom->cx + hand_dx;
    int16_t tip_y = geom->cy + hand_dy;

    int32_t ux = ((int32_t)hand_dx * 100) / hand_len;
    int32_t uy = ((int32_t)hand_dy * 100) / hand_len;
    int32_t nx = -uy;
    int32_t ny = ux;

    int16_t hand_core = (geom->screen_w * 46) / 1000;
    if (hand_core < 6) hand_core = 6;

    for (int size_try = 0; size_try < 2; size_try++) {
        int dw = (size_try == 0) ? 3 : 2;
        int dh = (size_try == 0) ? 5 : 3;
        int total_w_cells = str_len * dw;
        int total_h_cells = dh;
        int16_t est_w = (int16_t)((total_w_cells * span_x) / SUB_N);
        int16_t est_h = (int16_t)((total_h_cells * span_y) / SUB_N);

        int16_t cands[16][2];
        int num_cands = 0;

        int16_t fwd_dist = (int16_t)(est_h / 2 + 6);
        int16_t half_proj = (int16_t)((est_w * (nx < 0 ? -nx : nx) + est_h * (ny < 0 ? -ny : ny)) / 200);
        int16_t side_dist = hand_core + half_proj + 3;

        // On round dials the minute tip can extend past r_dial, so anchor flanking candidates inside r_dial
        int16_t base_len = hand_len;
        if (!geom->is_full_rect) {
            int16_t max_r = geom->r_dial - half_proj - 4;
            if (base_len > max_r) base_len = max_r;
        }
        int16_t anchor_x = geom->cx + (int16_t)((ux * base_len) / 100);
        int16_t anchor_y = geom->cy + (int16_t)((uy * base_len) / 100);

        // Ahead of tip
        cands[num_cands][0] = tip_x + (int16_t)((ux * fwd_dist) / 100);
        cands[num_cands][1] = tip_y + (int16_t)((uy * fwd_dist) / 100);
        num_cands++;

        // Sideways right / left of tip
        cands[num_cands][0] = tip_x + (int16_t)((nx * side_dist) / 100);
        cands[num_cands][1] = tip_y + (int16_t)((ny * side_dist) / 100);
        num_cands++;

        cands[num_cands][0] = tip_x - (int16_t)((nx * side_dist) / 100);
        cands[num_cands][1] = tip_y - (int16_t)((ny * side_dist) / 100);
        num_cands++;

        // Flanking back right / left along hand shaft (stepped inward to fit round rims & tight corners)
        for (int back = 0; back < 4 && num_cands + 2 <= 16; back++) {
            int16_t pull = (int16_t)(back * est_h);
            int16_t px = anchor_x - (int16_t)((ux * pull) / 100);
            int16_t py = anchor_y - (int16_t)((uy * pull) / 100);
            cands[num_cands][0] = px + (int16_t)((nx * side_dist) / 100);
            cands[num_cands][1] = py + (int16_t)((ny * side_dist) / 100);
            num_cands++;
            cands[num_cands][0] = px - (int16_t)((nx * side_dist) / 100);
            cands[num_cands][1] = py - (int16_t)((ny * side_dist) / 100);
            num_cands++;
        }

        // Above / Below / Left / Right
        cands[num_cands][0] = tip_x; cands[num_cands][1] = tip_y - est_h; num_cands++;
        cands[num_cands][0] = tip_x; cands[num_cands][1] = tip_y + est_h; num_cands++;
        cands[num_cands][0] = tip_x + est_w; cands[num_cands][1] = tip_y; num_cands++;
        cands[num_cands][0] = tip_x - est_w; cands[num_cands][1] = tip_y; num_cands++;

        for (int c = 0; c < num_cands; c++) {
            int16_t cx = cands[c][0];
            int16_t cy = cands[c][1];
            int gx = ((cx - origin_x) * SUB_N) / span_x - total_w_cells / 2;
            int gy = ((cy - origin_y) * SUB_N) / span_y - total_h_cells / 2;
            if (gx < 0) gx = 0;
            if (gy < 0) gy = 0;
            if (gx + total_w_cells > SUB_N) gx = SUB_N - total_w_cells;
            if (gy + total_h_cells > SUB_N) gy = SUB_N - total_h_cells;

            int16_t rx = origin_x + (gx * span_x) / SUB_N;
            int16_t ry = origin_y + (gy * span_y) / SUB_N;
            int16_t bw_px = origin_x + ((gx + total_w_cells) * span_x) / SUB_N - rx;
            int16_t bh_px = origin_y + ((gy + total_h_cells) * span_y) / SUB_N - ry;

            if (subgrid_is_free(occ, SUB_N, gx, gy, total_w_cells, total_h_cells) &&
                is_rect_completely_free_from_hands(geom, rx, ry, bw_px, bh_px, 1)) {
                for (int i = 0; i < str_len; i++) {
                    int cgx = gx + i * dw;
                    int16_t bx = origin_x + (cgx * span_x) / SUB_N;
                    int16_t by = origin_y + (gy * span_y) / SUB_N;
                    int16_t bw = origin_x + ((cgx + dw) * span_x) / SUB_N - bx;
                    int16_t bh = origin_y + ((gy + dh) * span_y) / SUB_N - by;
                    draw_glyph(ctx, find_glyph_index(str[i]), bx, by, bw, bh, true, fg_color);
                    subgrid_occupy(occ, cgx, gy, dw, dh);
                }
                return;
            }
        }
    }
}

static void render_organic_collage(Layer *layer, GContext *ctx, const DialGeometry *geom, GColor fg_color) {
    GRect bounds = layer_get_bounds(layer);
    int16_t min_dim = (bounds.size.w < bounds.size.h) ? bounds.size.w : bounds.size.h;
    int16_t span_x = geom->is_full_rect ? (bounds.size.w - 4) : (min_dim - 6);
    int16_t span_y = geom->is_full_rect ? (bounds.size.h - 4) : (min_dim - 6);
    int16_t origin_x = (bounds.size.w - span_x) / 2;
    int16_t origin_y = (bounds.size.h - span_y) / 2;

    int minute_salt = s_current_time.tm_hour * 60 + s_current_time.tm_min;

    uint64_t occ[SUB_N];
    for (int y = 0; y < SUB_N; y++) occ[y] = 0ULL;

    // 1. Atomic Day / Date Word ("SAT-31" or stacked "SAT" / "31")
    if (s_settings.show_date) {
        char date_word[10];
        char num_word[4];
        int wday = (s_current_time.tm_wday >= 0 && s_current_time.tm_wday < 7)
                   ? s_current_time.tm_wday : 0;
        snprintf(date_word, sizeof(date_word), "%s-%02d", s_day_names[wday], s_current_time.tm_mday);
        snprintf(num_word, sizeof(num_word), "%02d", s_current_time.tm_mday);
        bool placed = false;

        if (s_settings.max_char_size >= 4) {
            static const int cand_gy[6] = { 30, 11, 27, 14, 33, 8 };
            static const int cand_gx[5] = { 6, 4, 8, 2, 10 };
            for (int r = 0; r < 6 && !placed; r++) {
                for (int c = 0; c < 5 && !placed; c++) {
                    placed = try_place_organic_word(ctx, geom, occ, origin_x, origin_y,
                                                    span_x, span_y, date_word, 6,
                                                    cand_gx[c], cand_gy[r], 6, 8,
                                                    minute_salt, fg_color);
                }
            }
        }

        if (!placed) {
            static const int cand_gy[8] = { 30, 12, 26, 16, 34, 8, 21, 38 };
            static const int cand_gx[7] = { 12, 8, 16, 4, 20, 2, 24 };
            for (int r = 0; r < 8 && !placed; r++) {
                for (int c = 0; c < 7 && !placed; c++) {
                    placed = try_place_organic_word(ctx, geom, occ, origin_x, origin_y,
                                                    span_x, span_y, date_word, 6,
                                                    cand_gx[c], cand_gy[r], 4, 6,
                                                    minute_salt, fg_color);
                }
            }
        }

        if (!placed) {
            static const int cand_gy[8] = { 30, 12, 26, 16, 34, 8, 21, 38 };
            static const int cand_gx[8] = { 14, 6, 20, 4, 24, 2, 28, 10 };
            for (int r = 0; r < 8 && !placed; r++) {
                for (int c = 0; c < 8 && !placed; c++) {
                    placed = try_place_organic_word(ctx, geom, occ, origin_x, origin_y,
                                                    span_x, span_y, date_word, 6,
                                                    cand_gx[c], cand_gy[r], 3, 4,
                                                    minute_salt, fg_color);
                }
            }
        }

        // Stacked 2-line quadrant fallback ("SAT" over "31")
        if (!placed) {
            for (int size_try = 0; size_try < 2 && !placed; size_try++) {
                int dw = (size_try == 0) ? 4 : 3;
                int dh = (size_try == 0) ? 6 : 4;
                for (int gy0 = 4; gy0 <= SUB_N - 2 * dh && !placed; gy0 += 4) {
                    for (int gx0 = 2; gx0 <= SUB_N - 3 * dw && !placed; gx0 += 3) {
                        bool ok = true;
                        for (int i = 0; i < 3 && ok; i++) {
                            int gx = gx0 + i * dw;
                            int16_t bx = origin_x + (gx * span_x) / SUB_N;
                            int16_t bw = origin_x + ((gx + dw) * span_x) / SUB_N - bx;
                            int16_t by = origin_y + (gy0 * span_y) / SUB_N;
                            int16_t bh = origin_y + ((gy0 + dh) * span_y) / SUB_N - by;
                            if (!subgrid_is_free(occ, SUB_N, gx, gy0, dw, dh) ||
                                !is_rect_completely_free_from_hands(geom, bx, by, bw, bh, 1) ||
                                !glyph_fits_cleanly(geom, find_glyph_index(s_day_names[wday][i]), bx, by, bw, bh)) {
                                ok = false;
                            }
                        }
                        for (int i = 0; i < 2 && ok; i++) {
                            int gx = gx0 + (dw / 2) + i * dw;
                            int gy = gy0 + dh;
                            int16_t bx = origin_x + (gx * span_x) / SUB_N;
                            int16_t bw = origin_x + ((gx + dw) * span_x) / SUB_N - bx;
                            int16_t by = origin_y + (gy * span_y) / SUB_N;
                            int16_t bh = origin_y + ((gy + dh) * span_y) / SUB_N - by;
                            if (!subgrid_is_free(occ, SUB_N, gx, gy, dw, dh) ||
                                !is_rect_completely_free_from_hands(geom, bx, by, bw, bh, 1) ||
                                !glyph_fits_cleanly(geom, find_glyph_index(num_word[i]), bx, by, bw, bh)) {
                                ok = false;
                            }
                        }
                        if (ok) {
                            try_place_organic_word(ctx, geom, occ, origin_x, origin_y,
                                                   span_x, span_y, s_day_names[wday], 3,
                                                   gx0, gy0, dw, dh, 0, fg_color);
                            try_place_organic_word(ctx, geom, occ, origin_x, origin_y,
                                                   span_x, span_y, num_word, 2,
                                                   gx0 + (dw / 2), gy0 + dh, dw, dh, 0, fg_color);
                            placed = true;
                        }
                    }
                }
            }
        }
    }

    // 1b. Month Complication (e.g. "NOV")
    if (s_settings.show_month) {
        int mon = (s_current_time.tm_mon >= 0 && s_current_time.tm_mon < 12) ? s_current_time.tm_mon : 0;
        const char *month_str = s_month_names[mon];
        bool placed_mon = false;
        for (int size_try = 0; size_try < 2 && !placed_mon; size_try++) {
            int dw = (size_try == 0) ? 4 : 3;
            int dh = (size_try == 0) ? 6 : 4;
            for (int gy = 4; gy <= SUB_N - dh && !placed_mon; gy += 4) {
                for (int gx = 2; gx <= SUB_N - 3 * dw && !placed_mon; gx += 3) {
                    placed_mon = try_place_organic_word(ctx, geom, occ, origin_x, origin_y,
                                                        span_x, span_y, month_str, 3,
                                                        gx, gy, dw, dh,
                                                        minute_salt, fg_color);
                }
            }
        }
    }

    // 1c. Battery Complication (Single character filled rectangle)
    if (s_settings.show_battery) {
        uint8_t batt_rows[8];
        get_battery_glyph_rows(batt_rows);
        bool placed_batt = false;
        for (int size_try = 0; size_try < 2 && !placed_batt; size_try++) {
            int dw = (size_try == 0) ? 4 : 2;
            int dh = (size_try == 0) ? 6 : 3;
            for (int gy = 4; gy <= SUB_N - dh && !placed_batt; gy += 4) {
                for (int gx = SUB_N - dw - 2; gx >= 2 && !placed_batt; gx -= 3) {
                    if (subgrid_is_free(occ, SUB_N, gx, gy, dw, dh)) {
                        int16_t bx = origin_x + (gx * span_x) / SUB_N;
                        int16_t by = origin_y + (gy * span_y) / SUB_N;
                        int16_t bw = origin_x + ((gx + dw) * span_x) / SUB_N - bx;
                        int16_t bh = origin_y + ((gy + dh) * span_y) / SUB_N - by;
                        if (is_rect_completely_free_from_hands(geom, bx, by, bw, bh, 1)) {
                            draw_glyph_rows(ctx, batt_rows, bx, by, bw, bh, true, fg_color);
                            subgrid_occupy(occ, gx, gy, dw, dh);
                            placed_batt = true;
                        }
                    }
                }
            }
        }
    }

    // 1d. Hour Digits at Analog Hand Tip (Placed nearby outside hand corridor, never covering the hand tip)
    if (s_settings.show_hand_hour) {
        int h_val = clock_is_24h_style() ? s_current_time.tm_hour : (s_current_time.tm_hour % 12);
        if (!clock_is_24h_style() && h_val == 0) h_val = 12;
        char h_str[4];
        snprintf(h_str, sizeof(h_str), "%d", h_val);
        place_organic_tip_digits(ctx, geom, occ, origin_x, origin_y, span_x, span_y,
                                 h_str, strlen(h_str), geom->h_dx, geom->h_dy, geom->h_len, fg_color);
    }

    // 1e. Minute Digits at Analog Hand Tip (Placed nearby outside hand corridor, never covering the hand tip)
    if (s_settings.show_hand_minute) {
        char m_str[4];
        snprintf(m_str, sizeof(m_str), "%02d", s_current_time.tm_min);
        place_organic_tip_digits(ctx, geom, occ, origin_x, origin_y, span_x, span_y,
                                 m_str, 2, geom->m_dx, geom->m_dy, geom->m_len, fg_color);
    }

    // 2. Scattered Multi-Scale Pass (max_lvl down to min_lvl)
    int min_lvl = s_settings.min_char_size;
    if (min_lvl < 1) min_lvl = 1;
    if (min_lvl > 4) min_lvl = 4;
    int max_lvl = s_settings.max_char_size;
    if (max_lvl < min_lvl) max_lvl = min_lvl;
    if (max_lvl > 6) max_lvl = 6;
    int max_px_jitter = (s_settings.imperfection >= 40) ? 2 :
                        ((s_settings.imperfection >= 15) ? 1 : 0);

    for (int lvl = max_lvl; lvl >= min_lvl; lvl--) {
        int base_gw = LVL_W[lvl];
        int base_gh = LVL_H[lvl];
        uint16_t stride = LVL_STRIDE[lvl];

        int accept_pct;
        if (lvl == min_lvl) {
            accept_pct = 100; // Always fill base level for maximum density
        } else if (s_settings.big_char_bias >= 100) {
            accept_pct = 100;
        } else if (lvl >= 4) {
            accept_pct = 15 + (s_settings.big_char_bias * 75) / 100;
        } else {
            accept_pct = 20 + (s_settings.big_char_bias * 70) / 100;
        }

        int idx = (int)(fast_hash(lvl, minute_salt, 53) % SUB_CELLS);

        for (int step = 0; step < SUB_CELLS; step++) {
            int gx = idx % SUB_N;
            int gy = idx / SUB_N;
            idx = (idx + stride) % SUB_CELLS;

            uint32_t h = fast_hash(gx, gy, minute_salt + lvl * 19);
            int gw = base_gw;
            int gh = base_gh;
            if (lvl >= 3 && s_settings.imperfection >= 20) {
                if ((h & 0x7) == 0) gw++;
                else if ((h & 0x7) == 1) gh++;
            }

            if (!subgrid_is_free(occ, SUB_N, gx, gy, gw, gh)) continue;
            if (lvl > min_lvl && (int)((h >> 4) % 100) >= accept_pct) continue;

            int16_t bx = origin_x + (gx * span_x) / SUB_N;
            int16_t by = origin_y + (gy * span_y) / SUB_N;
            int16_t bw = origin_x + ((gx + gw) * span_x) / SUB_N - bx;
            int16_t bh = origin_y + ((gy + gh) * span_y) / SUB_N - by;

            if (max_px_jitter > 0) {
                bx += (int16_t)((int)((h >> 11) % (2 * max_px_jitter + 1)) - max_px_jitter);
                by += (int16_t)((int)((h >> 15) % (2 * max_px_jitter + 1)) - max_px_jitter);
            }

            uint8_t q[4];
            int total_cov = sample_rect_quadrants(geom, bx, by, bw, bh, q);
            if (total_cov == 0) continue;

            int min_cov = (lvl >= 4) ? 45 : ((lvl == 3) ? 21 : 12);
            if (total_cov < min_cov) continue;

            int16_t mid_x = bx + bw / 2;
            int16_t mid_y = by + bh / 2;
            bool near_hand = is_near_hands(geom, mid_x, mid_y);
            if (min_lvl > 1 && lvl == 1 && total_cov >= 45 && !near_hand) {
                continue;
            }
            if (!geom->is_full_rect && lvl == min_lvl && total_cov < 27 && !near_hand) {
                int skip_chance = (total_cov <= 18) ? (int)s_settings.imperfection
                                                    : ((int)s_settings.imperfection / 2);
                if ((int)((h >> 19) % 100) < skip_chance) continue;
            }

            bool allow_punct = ((int)((h >> 8) % 100) < (int)s_settings.punct_ratio);
            bool allow_micro = allow_punct && (lvl <= 2) && (total_cov <= 18) && ((h & 0x3) == 0);

            int g_idx = -1;
            if (total_cov >= 45) {
                int cand = (allow_punct && s_num_dense_punct > 0)
                           ? s_dense_punct[(h >> 12) % s_num_dense_punct]
                           : s_dense_alnum[(h >> 12) % s_num_dense_alnum];
                if (glyph_fits_cleanly(geom, cand, bx, by, bw, bh)) {
                    g_idx = cand;
                }
            } else {
                g_idx = match_contour_glyph(geom, q, total_cov, bx, by, bw, bh, allow_punct, allow_micro, h);
                if (g_idx < 0 && near_hand && !allow_punct && s_settings.punct_ratio > 0) {
                    g_idx = match_contour_glyph(geom, q, total_cov, bx, by, bw, bh, true, total_cov <= 15, h);
                }
            }

            if (g_idx >= 0) {
                draw_glyph(ctx, g_idx, bx, by, bw, bh, false, get_garbage_color(h, fg_color));
                if (lvl >= 4) {
                    occupy_organic_glyph_cells(occ, g_idx, gx, gy, gw, gh);
                } else {
                    subgrid_occupy(occ, gx, gy, gw, gh);
                }
            }
        }
    }

    // 3. Interior & Hand-Flank Alphanumeric Gap Sealer (keeps hands crisp when min_lvl >= 2)
    if (min_lvl >= 2) {
        int gw = 2, gh = 3;
        int idx = (int)(fast_hash(99, minute_salt, 71) % SUB_CELLS);
        for (int step = 0; step < SUB_CELLS; step++) {
            int gx = idx % SUB_N;
            int gy = idx / SUB_N;
            idx = (idx + 733) % SUB_CELLS;

            if (!subgrid_is_free(occ, SUB_N, gx, gy, gw, gh)) continue;

            int16_t bx = origin_x + (gx * span_x) / SUB_N;
            int16_t by = origin_y + (gy * span_y) / SUB_N;
            int16_t bw = origin_x + ((gx + gw) * span_x) / SUB_N - bx;
            int16_t bh = origin_y + ((gy + gh) * span_y) / SUB_N - by;

            uint8_t q[4];
            int total_cov = sample_rect_quadrants(geom, bx, by, bw, bh, q);
            bool near_hand = is_near_hands(geom, bx + bw / 2, by + bh / 2);

            if (total_cov >= 45 || (near_hand && total_cov >= 15)) {
                uint32_t h = fast_hash(gx, gy, minute_salt + 313);
                int g_idx;
                if (total_cov >= 45) {
                    int cand = s_dense_alnum[(h >> 5) % s_num_dense_alnum];
                    g_idx = glyph_fits_cleanly(geom, cand, bx, by, bw, bh) ? cand : -1;
                } else {
                    g_idx = match_contour_glyph(geom, q, total_cov, bx, by, bw, bh, false, false, h);
                    if (g_idx < 0 && near_hand && s_settings.punct_ratio > 0) {
                        g_idx = match_contour_glyph(geom, q, total_cov, bx, by, bw, bh, true, total_cov <= 15, h);
                    }
                }
                if (g_idx >= 0) {
                    draw_glyph(ctx, g_idx, bx, by, bw, bh, false, get_garbage_color(h, fg_color));
                    subgrid_occupy(occ, gx, gy, gw, gh);
                }
            }
        }
    }
}

// ============================================================================
// MAIN CANVAS UPDATE PROCEDURE
// ============================================================================

static bool s_anim_active = false;
static int32_t s_anim_progress = 1000; // 0 = 12:00, 1000 = current time

static void canvas_update_proc(Layer *layer, GContext *ctx) {
    GRect bounds = layer_get_bounds(layer);

    // Fetch fresh local time so ticks and settings reloads are always synchronized
    time_t now = time(NULL);
    struct tm *local_now = localtime(&now);
    if (local_now) {
        s_current_time = *local_now;
    }

    GColor bg_color = s_settings.invert_colors ? GColorWhite : GColorBlack;
    GColor fg_color = s_settings.invert_colors ? GColorBlack : GColorWhite;

    graphics_context_set_fill_color(ctx, bg_color);
    graphics_fill_rect(ctx, bounds, 0, GCornerNone);

    int16_t min_dim = (bounds.size.w < bounds.size.h) ? bounds.size.w : bounds.size.h;
    int16_t dial_span = min_dim - 6;

    DialGeometry geom;
    geom.screen_w = bounds.size.w;
    geom.screen_h = bounds.size.h;
    geom.cx = bounds.size.w / 2;
    geom.cy = bounds.size.h / 2;
    geom.is_full_rect = (s_settings.fill_mode == 1);
    geom.r_dial = (dial_span / 2) - 2;
    geom.r_dial_sq = (int32_t)geom.r_dial * (int32_t)geom.r_dial;

    int16_t r_rim_max = geom.r_dial + (dial_span / 22);
    geom.r_rim_max_sq = (int32_t)r_rim_max * (int32_t)r_rim_max;

    int16_t r_arbor = (dial_span * 48) / 1000;
    geom.r_arbor_sq = (int32_t)r_arbor * (int32_t)r_arbor;

    int hour = s_current_time.tm_hour % 12;
    int min = s_current_time.tm_min;

    int32_t m_angle = (min * TRIG_MAX_ANGLE) / 60;
    int32_t h_angle = ((hour * 60 + min) * TRIG_MAX_ANGLE) / 720;
    if (s_anim_active) {
        m_angle = (int32_t)(((int64_t)m_angle * s_anim_progress) / 1000);
        h_angle = (int32_t)(((int64_t)h_angle * s_anim_progress) / 1000);
    }

    int16_t h_len, m_len;
    if (geom.is_full_rect) {
        int16_t h_edge = ray_to_rect_distance(geom.cx, geom.cy, bounds.size.w, bounds.size.h, h_angle);
        int16_t m_edge = ray_to_rect_distance(geom.cx, geom.cy, bounds.size.w, bounds.size.h, m_angle);
        h_len = (h_edge * 48) / 100;
        m_len = (m_edge * 95) / 100;
    } else {
        h_len = (geom.r_dial * 48) / 100; // Distinctively short and stubby (48% radius)
        m_len = geom.r_dial + (dial_span / 24); // Full reach (104% radius)
    }
    geom.h_len = h_len;
    geom.m_len = m_len;

    int16_t h_core = (dial_span * 46) / 1000; // ~9.0px half-width (18px channel on Emery)
    int16_t h_near = h_core + (dial_span / 16);
    geom.h_core_w_sq = (int32_t)h_core * (int32_t)h_core;
    geom.h_near_w_sq = (int32_t)h_near * (int32_t)h_near;

    int32_t h_sin = sin_lookup(h_angle);
    int32_t h_cos = cos_lookup(h_angle);
    geom.h_x0 = geom.cx;
    geom.h_y0 = geom.cy;
    int16_t h_x1 = geom.cx + (int16_t)((h_sin * h_len) / TRIG_MAX_RATIO);
    int16_t h_y1 = geom.cy - (int16_t)((h_cos * h_len) / TRIG_MAX_RATIO);
    geom.h_dx = h_x1 - geom.h_x0;
    geom.h_dy = h_y1 - geom.h_y0;
    geom.h_len_sq = (int32_t)geom.h_dx * (int32_t)geom.h_dx +
                    (int32_t)geom.h_dy * (int32_t)geom.h_dy;

    int16_t m_core = (dial_span * 46) / 1000; // ~9.0px half-width (same width as hour hand)
    int16_t m_near = m_core + (dial_span / 16);
    geom.m_core_w_sq = (int32_t)m_core * (int32_t)m_core;
    geom.m_near_w_sq = (int32_t)m_near * (int32_t)m_near;

    int32_t m_sin = sin_lookup(m_angle);
    int32_t m_cos = cos_lookup(m_angle);
    geom.m_x0 = geom.cx;
    geom.m_y0 = geom.cy;
    int16_t m_x1 = geom.cx + (int16_t)((m_sin * m_len) / TRIG_MAX_RATIO);
    int16_t m_y1 = geom.cy - (int16_t)((m_cos * m_len) / TRIG_MAX_RATIO);
    geom.m_dx = m_x1 - geom.m_x0;
    geom.m_dy = m_y1 - geom.m_y0;
    geom.m_len_sq = (int32_t)geom.m_dx * (int32_t)geom.m_dx +
                    (int32_t)geom.m_dy * (int32_t)geom.m_dy;

    if (s_settings.layout_style == 0) {
        render_semi_grid(layer, ctx, &geom, fg_color);
    } else {
        render_organic_collage(layer, ctx, &geom, fg_color);
    }
}

// ============================================================================
// WINDOW & LIFECYCLE HANDLERS
// ============================================================================

// ============================================================================
// HAND ANIMATION (ACTIVATION & SHAKE)
// ============================================================================

#define ANIM_TOTAL_STEPS 10
#define ANIM_STEP_MS 100

static bool s_anim_round_trip = false;
static uint8_t s_anim_step = 0;
static AppTimer *s_anim_timer = NULL;

static void stop_hand_animation(void) {
    if (s_anim_timer) {
        app_timer_cancel(s_anim_timer);
        s_anim_timer = NULL;
    }
    s_anim_active = false;
    s_anim_progress = 1000;
}

static void anim_timer_callback(void *data) {
    s_anim_timer = NULL;
    s_anim_step++;
    if (s_anim_step >= ANIM_TOTAL_STEPS) {
        s_anim_active = false;
        s_anim_progress = 1000;
        if (s_canvas_layer) {
            layer_mark_dirty(s_canvas_layer);
        }
        return;
    }

    if (s_anim_round_trip) {
        int half = ANIM_TOTAL_STEPS / 2;
        if (s_anim_step <= half) {
            // Current time -> 12:00
            s_anim_progress = ((half - s_anim_step) * 1000) / half;
        } else {
            // 12:00 -> current time
            s_anim_progress = ((s_anim_step - half) * 1000) / (ANIM_TOTAL_STEPS - half);
        }
    } else {
        // 12:00 -> current time
        s_anim_progress = (s_anim_step * 1000) / ANIM_TOTAL_STEPS;
    }

    if (s_canvas_layer) {
        layer_mark_dirty(s_canvas_layer);
    }
    s_anim_timer = app_timer_register(ANIM_STEP_MS, anim_timer_callback, NULL);
}

static void start_hand_animation(bool round_trip) {
    if (!s_settings.animate_hands || !s_canvas_layer) return;
    stop_hand_animation();
    s_anim_active = true;
    s_anim_round_trip = round_trip;
    s_anim_step = 0;
    s_anim_progress = round_trip ? 1000 : 0;
    layer_mark_dirty(s_canvas_layer);
    s_anim_timer = app_timer_register(ANIM_STEP_MS, anim_timer_callback, NULL);
}

static void tap_handler(AccelAxisType axis, int32_t direction) {
    (void)axis;
    (void)direction;
    if (s_settings.animate_hands) {
        start_hand_animation(true);
    }
}

static bool s_accel_subscribed = false;

static void update_accel_subscription(void) {
    if (s_settings.animate_hands && !s_accel_subscribed) {
        accel_tap_service_subscribe(tap_handler);
        s_accel_subscribed = true;
    } else if (!s_settings.animate_hands && s_accel_subscribed) {
        accel_tap_service_unsubscribe();
        s_accel_subscribed = false;
        stop_hand_animation();
    }
}

static void tick_handler(struct tm *tick_time, TimeUnits units_changed) {
    s_current_time = *tick_time;
    if (s_canvas_layer) {
        layer_mark_dirty(s_canvas_layer);
    }
}

static void main_window_load(Window *window) {
    Layer *window_layer = window_get_root_layer(window);
    GRect bounds = layer_get_bounds(window_layer);

    s_canvas_layer = layer_create(bounds);
    layer_set_update_proc(s_canvas_layer, canvas_update_proc);
    layer_add_child(window_layer, s_canvas_layer);

    time_t now = time(NULL);
    s_current_time = *localtime(&now);

    if (s_settings.animate_hands) {
        start_hand_animation(false);
    }
}

static void main_window_unload(Window *window) {
    stop_hand_animation();
    if (s_canvas_layer) {
        layer_destroy(s_canvas_layer);
        s_canvas_layer = NULL;
    }
}

static void init(void) {
    init_glyph_tables();
    load_settings();

    app_message_register_inbox_received(inbox_received_callback);
    app_message_open(256, 64);

    s_main_window = window_create();
    window_set_background_color(s_main_window, GColorBlack);
    window_set_window_handlers(s_main_window, (WindowHandlers) {
        .load = main_window_load,
        .unload = main_window_unload
    });

    window_stack_push(s_main_window, true);
    tick_timer_service_subscribe(MINUTE_UNIT, tick_handler);
    update_accel_subscription();
}

static void deinit(void) {
    stop_hand_animation();
    if (s_accel_subscribed) {
        accel_tap_service_unsubscribe();
        s_accel_subscribed = false;
    }
    tick_timer_service_unsubscribe();
    app_message_deregister_callbacks();
    if (s_main_window) {
        window_destroy(s_main_window);
        s_main_window = NULL;
    }
}

int main(void) {
    init();
    app_event_loop();
    deinit();
    return 0;
}
