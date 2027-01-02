/*
 * ctr-i18n -- Core pure-C11 i18n engine (zero 3DS/UI/third-party deps, zero malloc)
 * Copyright (c) 2026 unfly93
 * SPDX-License-Identifier: MIT
 */

#include "ctr_i18n.h"

#include <stdio.h>
#include <string.h>

#define CTR_I18N_KEY_MAX        128u
#define CTR_I18N_IO_BUF_SIZE    512u
#define CTR_I18N_MAX_FMT_ARGS   32u
#define CTR_I18N_MAX_SKIP_DEPTH 32u

/* ============================================================================
 * Static state (zero heap allocations, minimal stack footprint for 3DS)
 * ============================================================================ */

static const CtrI18nTable* s_table = NULL;
static size_t              s_lang = 0u;
static char                s_active_code[CTR_I18N_CODE_MAX] = "en";
static char                s_override_dir[CTR_I18N_DIR_MAX] = "";

static char                s_ov_pool[CTR_I18N_OVERRIDE_POOL_SIZE];
static const char*         s_ov_ptrs[CTR_I18N_MAX_STRINGS];

/* Static scratch buffers to keep function stack usage tiny (< 256 bytes) */
static char                s_key_buf[CTR_I18N_KEY_MAX];
static uint8_t             s_io_buf[CTR_I18N_IO_BUF_SIZE];
static char                s_path_buf[CTR_I18N_DIR_MAX + CTR_I18N_CODE_MAX + 8u];

/* ============================================================================
 * Case-insensitive ASCII helpers
 * ============================================================================ */

static char ascii_lower(char c) {
    if (c >= 'A' && c <= 'Z') {
        return (char)(c - 'A' + 'a');
    }
    return c;
}

static char ascii_upper(char c) {
    if (c >= 'a' && c <= 'z') {
        return (char)(c - 'a' + 'A');
    }
    return c;
}

static bool ascii_is_alpha(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

static bool ascii_is_digit(char c) {
    return (c >= '0' && c <= '9');
}

static bool ascii_is_alnum(char c) {
    return ascii_is_alpha(c) || ascii_is_digit(c);
}

static bool ascii_streq_ci(const char* a, const char* b) {
    if (!a || !b) {
        return false;
    }
    while (*a && *b) {
        if (ascii_lower(*a) != ascii_lower(*b)) {
            return false;
        }
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}

static bool copy_str(char* dst, size_t dst_cap, const char* src) {
    if (!dst || dst_cap == 0u) {
        return false;
    }
    if (!src) {
        dst[0] = '\0';
        return true;
    }
    size_t len = strlen(src);
    if (len >= dst_cap) {
        len = dst_cap - 1u;
    }
    memcpy(dst, src, len);
    dst[len] = '\0';
    return true;
}

static bool is_safe_lang_filename(const char* code) {
    if (!code || code[0] == '\0') {
        return false;
    }
    size_t len = 0u;
    for (const char* p = code; *p != '\0'; ++p) {
        char c = *p;
        if (!ascii_is_alnum(c) && c != '-' && c != '_') {
            return false;
        }
        ++len;
        if (len >= CTR_I18N_CODE_MAX) {
            return false;
        }
    }
    return true;
}

/* ============================================================================
 * BCP-47 language code normalization
 * ============================================================================ */

static const char* canonical_known_code(const char* lower_dash) {
    /* Simplified Chinese */
    if (strcmp(lower_dash, "zh") == 0 ||
        strcmp(lower_dash, "zh-cn") == 0 ||
        strcmp(lower_dash, "zh-hans") == 0 ||
        strcmp(lower_dash, "zh-hans-cn") == 0 ||
        strcmp(lower_dash, "zh-sg") == 0 ||
        strcmp(lower_dash, "chs") == 0 ||
        strcmp(lower_dash, "cn") == 0) {
        return "zh-CN";
    }
    /* Traditional Chinese */
    if (strcmp(lower_dash, "tw") == 0 ||
        strcmp(lower_dash, "zh-tw") == 0 ||
        strcmp(lower_dash, "zh-hant") == 0 ||
        strcmp(lower_dash, "zh-hant-tw") == 0 ||
        strcmp(lower_dash, "zh-hk") == 0 ||
        strcmp(lower_dash, "zh-mo") == 0 ||
        strcmp(lower_dash, "cht") == 0) {
        return "zh-TW";
    }
    /* Japanese */
    if (strcmp(lower_dash, "ja") == 0 ||
        strcmp(lower_dash, "jp") == 0 ||
        strcmp(lower_dash, "ja-jp") == 0) {
        return "ja";
    }
    /* English */
    if (strcmp(lower_dash, "en") == 0 ||
        strcmp(lower_dash, "en-us") == 0 ||
        strcmp(lower_dash, "en-gb") == 0 ||
        strcmp(lower_dash, "en-au") == 0) {
        return "en";
    }
    /* Other 3DS official system languages (distinct regional tags like fr-CA / es-MX / pt-BR
     * are preserved so exact packs load first, then ctr_i18n_set_by_code downgrades to base) */
    if (strcmp(lower_dash, "fr") == 0 || strcmp(lower_dash, "fr-fr") == 0) return "fr";
    if (strcmp(lower_dash, "de") == 0 || strcmp(lower_dash, "de-de") == 0) return "de";
    if (strcmp(lower_dash, "es") == 0 || strcmp(lower_dash, "es-es") == 0) return "es";
    if (strcmp(lower_dash, "it") == 0 || strcmp(lower_dash, "it-it") == 0) return "it";
    if (strcmp(lower_dash, "ko") == 0 || strcmp(lower_dash, "kr") == 0 || strcmp(lower_dash, "ko-kr") == 0) return "ko";
    if (strcmp(lower_dash, "nl") == 0 || strcmp(lower_dash, "nl-nl") == 0) return "nl";
    if (strcmp(lower_dash, "pt") == 0 || strcmp(lower_dash, "pt-pt") == 0) return "pt";
    if (strcmp(lower_dash, "ru") == 0 || strcmp(lower_dash, "ru-ru") == 0) return "ru";
    return NULL;
}

static bool normalize_custom_bcp47(const char* raw, char* out, size_t out_cap) {
    /* Validate basic BCP-47 subtags: [a-z]{2,3}(-[a-zA-Z0-9]{2,8})* */
    size_t out_pos = 0u;
    size_t subtag_idx = 0u;
    const char* p = raw;

    while (*p != '\0') {
        const char* start = p;
        size_t slen = 0u;
        while (*p != '\0' && *p != '-' && *p != '_') {
            if (!ascii_is_alnum(*p)) {
                return false;
            }
            ++p;
            ++slen;
        }
        if (subtag_idx == 0u) {
            if (slen < 2u || slen > 3u) {
                return false;
            }
            for (size_t i = 0u; i < slen; ++i) {
                if (!ascii_is_alpha(start[i])) {
                    return false;
                }
            }
        } else {
            if (slen < 2u || slen > 8u) {
                return false;
            }
            if (out_pos + 1u >= out_cap) {
                return false;
            }
            out[out_pos++] = '-';
        }

        if (out_pos + slen >= out_cap) {
            return false;
        }

        /* Canonical BCP-47 casing:
         * - primary language (subtag 0): lowercase ("pt")
         * - 2-letter region subtag (>0): UPPERCASE ("BR")
         * - 4-letter script subtag (>0, all alpha): Titlecase ("Latn")
         * - other subtags: lowercase */
        bool all_alpha = true;
        for (size_t i = 0u; i < slen; ++i) {
            if (!ascii_is_alpha(start[i])) {
                all_alpha = false;
                break;
            }
        }
        for (size_t i = 0u; i < slen; ++i) {
            char c = start[i];
            if (subtag_idx == 0u) {
                out[out_pos++] = ascii_lower(c);
            } else if (slen == 2u && all_alpha) {
                out[out_pos++] = ascii_upper(c);
            } else if (slen == 4u && all_alpha) {
                out[out_pos++] = (i == 0u) ? ascii_upper(c) : ascii_lower(c);
            } else {
                out[out_pos++] = ascii_lower(c);
            }
        }

        ++subtag_idx;
        if (*p == '-' || *p == '_') {
            ++p;
            if (*p == '\0') {
                return false; /* trailing separator */
            }
        }
    }

    if (subtag_idx == 0u || out_pos == 0u) {
        return false;
    }
    out[out_pos] = '\0';
    return true;
}

const char* ctr_i18n_normalize_code(const char* raw_code, char* out, size_t out_cap) {
    if (!out || out_cap < 3u) {
        return "en";
    }
    if (!raw_code || raw_code[0] == '\0') {
        copy_str(out, out_cap, "en");
        return out;
    }

    /* Trim leading/trailing ASCII whitespace into a tiny local buffer */
    while (*raw_code == ' ' || *raw_code == '\t' || *raw_code == '\r' || *raw_code == '\n') {
        ++raw_code;
    }
    size_t len = strlen(raw_code);
    while (len > 0u && (raw_code[len - 1u] == ' ' || raw_code[len - 1u] == '\t' ||
                        raw_code[len - 1u] == '\r' || raw_code[len - 1u] == '\n')) {
        --len;
    }
    if (len == 0u || len >= CTR_I18N_CODE_MAX) {
        copy_str(out, out_cap, "en");
        return out;
    }

    char lower_dash[CTR_I18N_CODE_MAX];
    for (size_t i = 0u; i < len; ++i) {
        char c = raw_code[i];
        if (!ascii_is_alnum(c) && c != '-' && c != '_') {
            /* Reject '/', '\\', '.', whitespace, control chars, etc. */
            copy_str(out, out_cap, "en");
            return out;
        }
        lower_dash[i] = (c == '_') ? '-' : ascii_lower(c);
    }
    lower_dash[len] = '\0';

    const char* known = canonical_known_code(lower_dash);
    if (known) {
        copy_str(out, out_cap, known);
        return out;
    }

    if (normalize_custom_bcp47(lower_dash, out, out_cap)) {
        return out;
    }

    copy_str(out, out_cap, "en");
    return out;
}

/* ============================================================================
 * Unified printf format-specifier validator (ARM32 ABI + POSIX %n$ support)
 * ============================================================================ */

typedef enum {
    FMT_ARG_NONE    = 0,
    FMT_ARG_INT32   = 1, /* hh/h/none/l/z/t + d/i (32-bit on ARM32) */
    FMT_ARG_UINT32  = 2, /* hh/h/none/l/z/t + u/o/x/X (32-bit on ARM32) */
    FMT_ARG_INT64   = 3, /* ll/j + d/i (64-bit on ARM32) */
    FMT_ARG_UINT64  = 4, /* ll/j + u/o/x/X (64-bit on ARM32) */
    FMT_ARG_DOUBLE  = 5, /* none/l + f/F/e/E/g/G/a/A */
    FMT_ARG_LDOUBLE = 6, /* L + f/F/e/E/g/G/a/A */
    FMT_ARG_CHAR    = 7, /* c */
    FMT_ARG_WCHAR   = 8, /* lc */
    FMT_ARG_STR     = 9, /* s */
    FMT_ARG_WSTR    = 10,/* ls */
    FMT_ARG_PTR     = 11 /* p */
} FmtArgType;

typedef enum {
    LEN_NONE = 0,
    LEN_HH,
    LEN_H,
    LEN_L,
    LEN_LL,
    LEN_J,
    LEN_Z,
    LEN_T,
    LEN_CAP_L
} FmtLenMod;

typedef struct {
    uint8_t types[CTR_I18N_MAX_FMT_ARGS];
    size_t  count;
} FmtSig;

static bool record_fmt_arg(FmtSig* sig, size_t slot_1based, FmtArgType t, size_t* max_slot) {
    if (slot_1based == 0u || slot_1based > CTR_I18N_MAX_FMT_ARGS) {
        return false;
    }
    size_t idx = slot_1based - 1u;
    if (sig->types[idx] != FMT_ARG_NONE && sig->types[idx] != (uint8_t)t) {
        return false; /* conflicting types assigned to the same positional slot */
    }
    sig->types[idx] = (uint8_t)t;
    if (slot_1based > *max_slot) {
        *max_slot = slot_1based;
    }
    return true;
}

static bool parse_pos_index(const char** pp, size_t* out_idx) {
    const char* p = *pp;
    if (!ascii_is_digit(*p) || *p == '0') {
        return false;
    }
    size_t val = 0u;
    while (ascii_is_digit(*p)) {
        val = val * 10u + (size_t)(*p - '0');
        if (val > CTR_I18N_MAX_FMT_ARGS) {
            return false;
        }
        ++p;
    }
    if (*p != '$') {
        return false;
    }
    *pp = p + 1;
    *out_idx = val;
    return true;
}

static bool parse_fmt_sig(const char* fmt, FmtSig* out_sig) {
    if (!fmt || !out_sig) {
        return false;
    }
    memset(out_sig, 0, sizeof(*out_sig));

    int mode = 0; /* 0 = undecided, 1 = sequential, 2 = positional */
    size_t seq_idx = 0u;
    size_t max_slot = 0u;

    const char* p = fmt;
    while (*p != '\0') {
        if (*p != '%') {
            ++p;
            continue;
        }
        ++p;
        if (*p == '%') {
            ++p;
            continue;
        }
        if (*p == '\0') {
            return false; /* dangling '%' */
        }

        /* Optional positional argument index: %n$ */
        size_t conv_slot = 0u;
        const char* probe = p;
        if (parse_pos_index(&probe, &conv_slot)) {
            if (mode == 1) {
                return false; /* mixed sequential and positional */
            }
            mode = 2;
            p = probe;
        } else {
            if (mode == 2) {
                return false; /* mixed positional and sequential */
            }
            mode = 1;
        }

        /* Flags */
        while (*p == '-' || *p == '+' || *p == ' ' || *p == '#' || *p == '0' || *p == '\'') {
            ++p;
        }

        /* Width: '*' (with optional m$) or digits */
        if (*p == '*') {
            ++p;
            size_t w_slot = 0u;
            const char* wprobe = p;
            if (parse_pos_index(&wprobe, &w_slot)) {
                if (mode != 2) {
                    return false;
                }
                p = wprobe;
                if (!record_fmt_arg(out_sig, w_slot, FMT_ARG_INT32, &max_slot)) {
                    return false;
                }
            } else {
                if (mode != 1) {
                    return false;
                }
                ++seq_idx;
                if (!record_fmt_arg(out_sig, seq_idx, FMT_ARG_INT32, &max_slot)) {
                    return false;
                }
            }
        } else {
            while (ascii_is_digit(*p)) {
                ++p;
            }
        }

        /* Precision: '.' followed by '*' (with optional m$) or digits */
        if (*p == '.') {
            ++p;
            if (*p == '*') {
                ++p;
                size_t p_slot = 0u;
                const char* pprobe = p;
                if (parse_pos_index(&pprobe, &p_slot)) {
                    if (mode != 2) {
                        return false;
                    }
                    p = pprobe;
                    if (!record_fmt_arg(out_sig, p_slot, FMT_ARG_INT32, &max_slot)) {
                        return false;
                    }
                } else {
                    if (mode != 1) {
                        return false;
                    }
                    ++seq_idx;
                    if (!record_fmt_arg(out_sig, seq_idx, FMT_ARG_INT32, &max_slot)) {
                        return false;
                    }
                }
            } else {
                while (ascii_is_digit(*p)) {
                    ++p;
                }
            }
        }

        /* Length modifier */
        FmtLenMod lmod = LEN_NONE;
        if (*p == 'h') {
            ++p;
            if (*p == 'h') {
                lmod = LEN_HH;
                ++p;
            } else {
                lmod = LEN_H;
            }
        } else if (*p == 'l') {
            ++p;
            if (*p == 'l') {
                lmod = LEN_LL;
                ++p;
            } else {
                lmod = LEN_L;
            }
        } else if (*p == 'j') {
            lmod = LEN_J;
            ++p;
        } else if (*p == 'z') {
            lmod = LEN_Z;
            ++p;
        } else if (*p == 't') {
            lmod = LEN_T;
            ++p;
        } else if (*p == 'L') {
            lmod = LEN_CAP_L;
            ++p;
        }

        /* Conversion specifier */
        char spec = *p;
        if (spec == '\0') {
            return false;
        }
        ++p;

        FmtArgType arg_type = FMT_ARG_NONE;
        switch (spec) {
            case 'd':
            case 'i':
                if (lmod == LEN_CAP_L) {
                    return false;
                }
                arg_type = (lmod == LEN_LL || lmod == LEN_J) ? FMT_ARG_INT64 : FMT_ARG_INT32;
                break;

            case 'u':
            case 'o':
            case 'x':
            case 'X':
                if (lmod == LEN_CAP_L) {
                    return false;
                }
                arg_type = (lmod == LEN_LL || lmod == LEN_J) ? FMT_ARG_UINT64 : FMT_ARG_UINT32;
                break;

            case 'f':
            case 'F':
            case 'e':
            case 'E':
            case 'g':
            case 'G':
            case 'a':
            case 'A':
                if (lmod == LEN_NONE || lmod == LEN_L) {
                    arg_type = FMT_ARG_DOUBLE;
                } else if (lmod == LEN_CAP_L) {
                    arg_type = FMT_ARG_LDOUBLE;
                } else {
                    return false;
                }
                break;

            case 'c':
                if (lmod == LEN_NONE) {
                    arg_type = FMT_ARG_CHAR;
                } else if (lmod == LEN_L) {
                    arg_type = FMT_ARG_WCHAR;
                } else {
                    return false;
                }
                break;

            case 's':
                if (lmod == LEN_NONE) {
                    arg_type = FMT_ARG_STR;
                } else if (lmod == LEN_L) {
                    arg_type = FMT_ARG_WSTR;
                } else {
                    return false;
                }
                break;

            case 'p':
                if (lmod != LEN_NONE) {
                    return false;
                }
                arg_type = FMT_ARG_PTR;
                break;

            case 'n':
            default:
                /* Explicitly forbid %n and any unknown specifier */
                return false;
        }

        if (mode == 2) {
            if (!record_fmt_arg(out_sig, conv_slot, arg_type, &max_slot)) {
                return false;
            }
        } else {
            ++seq_idx;
            if (!record_fmt_arg(out_sig, seq_idx, arg_type, &max_slot)) {
                return false;
            }
        }
    }

    /* POSIX requires positional arguments 1..max_slot to have no gaps */
    if (mode == 2) {
        for (size_t i = 0u; i < max_slot; ++i) {
            if (out_sig->types[i] == FMT_ARG_NONE) {
                return false;
            }
        }
    }

    out_sig->count = max_slot;
    return true;
}

bool ctr_i18n_fmt_compatible(const char* reference_fmt, const char* candidate_fmt) {
    if (!reference_fmt || !candidate_fmt) {
        return false;
    }
    FmtSig ref_sig;
    FmtSig cand_sig;
    if (!parse_fmt_sig(reference_fmt, &ref_sig)) {
        return false;
    }
    if (!parse_fmt_sig(candidate_fmt, &cand_sig)) {
        return false;
    }
    if (ref_sig.count != cand_sig.count) {
        return false;
    }
    if (ref_sig.count == 0u) {
        return true;
    }
    return memcmp(ref_sig.types, cand_sig.types, ref_sig.count) == 0;
}

/* ============================================================================
 * Single-pass streaming flat-JSON reader (zero malloc, tiny stack, BOM-safe)
 * ============================================================================ */

typedef struct {
    FILE*          fp;
    const uint8_t* mem;
    size_t         mem_len;
    size_t         mem_pos;
    size_t         buf_pos;
    size_t         buf_len;
    size_t         total_read;
    int            peeked;
    bool           has_peek;
    bool           limit_hit;
} JsonReader;

static void jr_init_file(JsonReader* jr, FILE* fp) {
    memset(jr, 0, sizeof(*jr));
    jr->fp = fp;
}

static void jr_init_mem(JsonReader* jr, const char* data, size_t len) {
    memset(jr, 0, sizeof(*jr));
    jr->mem = (const uint8_t*)data;
    jr->mem_len = len;
}

static int jr_getc_raw(JsonReader* jr) {
    if (jr->total_read >= CTR_I18N_MAX_OVERRIDE_FILE_SIZE) {
        jr->limit_hit = true;
        return -1;
    }
    if (jr->fp) {
        if (jr->buf_pos >= jr->buf_len) {
            jr->buf_len = fread(s_io_buf, 1u, sizeof(s_io_buf), jr->fp);
            jr->buf_pos = 0u;
            if (jr->buf_len == 0u) {
                return -1;
            }
        }
        jr->total_read++;
        return (int)s_io_buf[jr->buf_pos++];
    }
    if (jr->mem && jr->mem_pos < jr->mem_len) {
        jr->total_read++;
        return (int)jr->mem[jr->mem_pos++];
    }
    return -1;
}

static int jr_peek(JsonReader* jr) {
    if (!jr->has_peek) {
        jr->peeked = jr_getc_raw(jr);
        jr->has_peek = true;
    }
    return jr->peeked;
}

static int jr_next(JsonReader* jr) {
    if (jr->has_peek) {
        jr->has_peek = false;
        return jr->peeked;
    }
    return jr_getc_raw(jr);
}

static void jr_skip_bom(JsonReader* jr) {
    if (jr_peek(jr) != 0xEF) {
        return;
    }
    /* Consume 0xEF; if followed by 0xBB 0xBF, consume BOM; otherwise syntax will fail cleanly */
    (void)jr_next(jr);
    if (jr_peek(jr) == 0xBB) {
        (void)jr_next(jr);
        if (jr_peek(jr) == 0xBF) {
            (void)jr_next(jr);
        }
    }
}

static void jr_skip_ws(JsonReader* jr) {
    for (;;) {
        int c = jr_peek(jr);
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            (void)jr_next(jr);
        } else {
            break;
        }
    }
}

static int hex_nibble(int c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static bool jr_read_hex4(JsonReader* jr, uint16_t* out_val) {
    uint16_t v = 0u;
    for (int i = 0; i < 4; ++i) {
        int c = jr_next(jr);
        int d = hex_nibble(c);
        if (d < 0) {
            return false;
        }
        v = (uint16_t)((v << 4) | (uint16_t)d);
    }
    *out_val = v;
    return true;
}

static size_t encode_utf8(uint32_t cp, char* out, size_t cap) {
    if (cp <= 0x7Fu) {
        if (cap < 1u) return 0u;
        out[0] = (char)cp;
        return 1u;
    }
    if (cp <= 0x7FFu) {
        if (cap < 2u) return 0u;
        out[0] = (char)(0xC0u | (cp >> 6));
        out[1] = (char)(0x80u | (cp & 0x3Fu));
        return 2u;
    }
    if (cp <= 0xFFFFu) {
        if (cap < 3u) return 0u;
        out[0] = (char)(0xE0u | (cp >> 12));
        out[1] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
        out[2] = (char)(0x80u | (cp & 0x3Fu));
        return 3u;
    }
    if (cp <= 0x10FFFFu) {
        if (cap < 4u) return 0u;
        out[0] = (char)(0xF0u | (cp >> 18));
        out[1] = (char)(0x80u | ((cp >> 12) & 0x3Fu));
        out[2] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
        out[3] = (char)(0x80u | (cp & 0x3Fu));
        return 4u;
    }
    return 0u;
}

typedef enum {
    STR_OK       = 0, /* Valid JSON string decoded completely */
    STR_REJECTED = 1, /* Syntactically terminated, but pool overflow / \u0000 / lone surrogate */
    STR_SYNTAX   = 2  /* Broken JSON syntax (unterminated string, invalid escape) */
} JsonStrResult;

/*
 * Parse a JSON string into dst[0..dst_cap-1].
 * On STR_REJECTED, the closing '"' HAS been consumed so caller can keep scanning subsequent pairs,
 * and caller must discard dst (rolling back pool_pos without leaving truncated UTF-8).
 */
static JsonStrResult jr_read_string(JsonReader* jr, char* dst, size_t dst_cap, size_t* out_len) {
    if (jr_next(jr) != '"') {
        return STR_SYNTAX;
    }

    size_t pos = 0u;
    bool rejected = (dst == NULL || dst_cap == 0u);

    for (;;) {
        int c = jr_next(jr);
        if (c < 0) {
            return STR_SYNTAX;
        }
        if (c == '"') {
            if (!rejected) {
                if (pos >= dst_cap) {
                    return STR_REJECTED;
                }
                dst[pos] = '\0';
                if (out_len) {
                    *out_len = pos;
                }
                return STR_OK;
            }
            return STR_REJECTED;
        }
        if (c < 0x20) {
            /* Unescaped control characters are illegal in RFC 8259 */
            return STR_SYNTAX;
        }

        if (c != '\\') {
            if (!rejected) {
                if (pos + 1u < dst_cap) {
                    dst[pos++] = (char)c;
                } else {
                    rejected = true;
                }
            }
            continue;
        }

        /* Escape sequence */
        int esc = jr_next(jr);
        if (esc < 0) {
            return STR_SYNTAX;
        }
        char mapped = 0;
        switch (esc) {
            case '"':  mapped = '"';  break;
            case '\\': mapped = '\\'; break;
            case '/':  mapped = '/';  break;
            case 'b':  mapped = '\b'; break;
            case 'f':  mapped = '\f'; break;
            case 'n':  mapped = '\n'; break;
            case 'r':  mapped = '\r'; break;
            case 't':  mapped = '\t'; break;
            case 'u': {
                uint16_t u1 = 0u;
                if (!jr_read_hex4(jr, &u1)) {
                    return STR_SYNTAX;
                }
                if (u1 == 0u) {
                    /* Reject embedded NUL (\u0000) */
                    rejected = true;
                    continue;
                }
                uint32_t cp = (uint32_t)u1;
                if (u1 >= 0xDC00u && u1 <= 0xDFFFu) {
                    /* Lone low surrogate */
                    rejected = true;
                    continue;
                }
                if (u1 >= 0xD800u && u1 <= 0xDBFFu) {
                    /* High surrogate must be followed immediately by \uXXXX low surrogate */
                    if (jr_peek(jr) != '\\') {
                        rejected = true;
                        continue;
                    }
                    (void)jr_next(jr);
                    if (jr_peek(jr) != 'u') {
                        /* Lone high surrogate followed by another escape sequence */
                        rejected = true;
                        int next_esc = jr_next(jr);
                        if (next_esc != '"' && next_esc != '\\' && next_esc != '/' &&
                            next_esc != 'b' && next_esc != 'f' && next_esc != 'n' &&
                            next_esc != 'r' && next_esc != 't') {
                            return STR_SYNTAX;
                        }
                        continue;
                    }
                    (void)jr_next(jr);
                    uint16_t u2 = 0u;
                    if (!jr_read_hex4(jr, &u2)) {
                        return STR_SYNTAX;
                    }
                    if (u2 < 0xDC00u || u2 > 0xDFFFu) {
                        /* Not a valid low surrogate */
                        rejected = true;
                        continue;
                    }
                    cp = 0x10000u + (((uint32_t)(u1 - 0xD800u) << 10) | (uint32_t)(u2 - 0xDC00u));
                }

                if (!rejected) {
                    size_t avail = (pos < dst_cap) ? (dst_cap - 1u - pos) : 0u;
                    size_t written = encode_utf8(cp, dst + pos, avail);
                    if (written == 0u) {
                        /* Pool full: discard whole string cleanly, never truncate UTF-8 */
                        rejected = true;
                    } else {
                        pos += written;
                    }
                }
                continue;
            }
            default:
                return STR_SYNTAX;
        }

        if (!rejected) {
            if (pos + 1u < dst_cap) {
                dst[pos++] = mapped;
            } else {
                rejected = true;
            }
        }
    }
}

static bool jr_skip_string(JsonReader* jr) {
    if (jr_next(jr) != '"') {
        return false;
    }
    for (;;) {
        int c = jr_next(jr);
        if (c < 0 || c < 0x20) {
            return false;
        }
        if (c == '"') {
            return true;
        }
        if (c == '\\') {
            int esc = jr_next(jr);
            if (esc < 0) {
                return false;
            }
            if (esc == 'u') {
                uint16_t dummy = 0u;
                if (!jr_read_hex4(jr, &dummy)) {
                    return false;
                }
            }
        }
    }
}

static bool jr_skip_literal(JsonReader* jr, const char* expected) {
    for (const char* p = expected; *p != '\0'; ++p) {
        if (jr_next(jr) != (int)(unsigned char)*p) {
            return false;
        }
    }
    return true;
}

static bool jr_skip_number(JsonReader* jr) {
    int c = jr_peek(jr);
    if (c == '-') {
        (void)jr_next(jr);
    }
    c = jr_peek(jr);
    if (!ascii_is_digit((char)c)) {
        return false;
    }
    while (ascii_is_digit((char)jr_peek(jr))) {
        (void)jr_next(jr);
    }
    if (jr_peek(jr) == '.') {
        (void)jr_next(jr);
        if (!ascii_is_digit((char)jr_peek(jr))) {
            return false;
        }
        while (ascii_is_digit((char)jr_peek(jr))) {
            (void)jr_next(jr);
        }
    }
    c = jr_peek(jr);
    if (c == 'e' || c == 'E') {
        (void)jr_next(jr);
        c = jr_peek(jr);
        if (c == '+' || c == '-') {
            (void)jr_next(jr);
        }
        if (!ascii_is_digit((char)jr_peek(jr))) {
            return false;
        }
        while (ascii_is_digit((char)jr_peek(jr))) {
            (void)jr_next(jr);
        }
    }
    return true;
}

/* Iterative non-recursive skipper for non-string JSON values (objects, arrays, numbers, bools, null). */
static bool jr_skip_value(JsonReader* jr) {
    jr_skip_ws(jr);
    int c = jr_peek(jr);
    if (c < 0) {
        return false;
    }
    if (c == '"') {
        return jr_skip_string(jr);
    }
    if (c == 't') {
        return jr_skip_literal(jr, "true");
    }
    if (c == 'f') {
        return jr_skip_literal(jr, "false");
    }
    if (c == 'n') {
        return jr_skip_literal(jr, "null");
    }
    if (c == '-' || ascii_is_digit((char)c)) {
        return jr_skip_number(jr);
    }
    if (c != '{' && c != '[') {
        return false;
    }

    char stack[CTR_I18N_MAX_SKIP_DEPTH];
    size_t depth = 0u;
    stack[depth++] = (c == '{') ? '}' : ']';
    (void)jr_next(jr);

    while (depth > 0u) {
        int ch = jr_peek(jr);
        if (ch < 0) {
            return false;
        }
        if (ch == '"') {
            if (!jr_skip_string(jr)) {
                return false;
            }
            continue;
        }
        (void)jr_next(jr);
        if (ch == '{' || ch == '[') {
            if (depth >= CTR_I18N_MAX_SKIP_DEPTH) {
                return false;
            }
            stack[depth++] = (ch == '{') ? '}' : ']';
        } else if (ch == '}' || ch == ']') {
            if (stack[depth - 1u] != (char)ch) {
                return false;
            }
            --depth;
        }
    }
    return true;
}

/* ============================================================================
 * Override management
 * ============================================================================ */

static void clear_overrides(void) {
    memset(s_ov_ptrs, 0, sizeof(s_ov_ptrs));
    s_ov_pool[0] = '\0';
}

static bool find_key_index(const char* key, size_t* out_idx) {
    if (!s_table || !key) {
        return false;
    }
    for (size_t i = 0u; i < s_table->str_count; ++i) {
        if (s_table->keys[i] && strcmp(s_table->keys[i], key) == 0) {
            *out_idx = i;
            return true;
        }
    }
    return false;
}

static bool build_override_path(const char* lang_code) {
    if (s_override_dir[0] == '\0' || !is_safe_lang_filename(lang_code)) {
        return false;
    }
    size_t dlen = strlen(s_override_dir);
    while (dlen > 0u && (s_override_dir[dlen - 1u] == '/' || s_override_dir[dlen - 1u] == '\\')) {
        --dlen;
    }
    size_t clen = strlen(lang_code);
    /* Format: <dir>/<lang_code>.json\0 */
    if (dlen + 1u + clen + 5u + 1u > sizeof(s_path_buf)) {
        return false;
    }
    size_t pos = 0u;
    if (dlen > 0u) {
        memcpy(s_path_buf + pos, s_override_dir, dlen);
        pos += dlen;
    }
    s_path_buf[pos++] = '/';
    memcpy(s_path_buf + pos, lang_code, clen);
    pos += clen;
    memcpy(s_path_buf + pos, ".json", 6u); /* includes NUL */
    return true;
}

static size_t parse_override_stream(JsonReader* jr) {
    clear_overrides();
    if (!s_table) {
        return 0u;
    }

    jr_skip_bom(jr);
    jr_skip_ws(jr);
    if (jr_next(jr) != '{') {
        return 0u;
    }

    size_t pool_pos = 0u;
    size_t loaded = 0u;
    bool first = true;

    for (;;) {
        jr_skip_ws(jr);
        int c = jr_peek(jr);
        if (c == '}') {
            (void)jr_next(jr);
            break;
        }
        if (!first) {
            if (c != ',') {
                break;
            }
            (void)jr_next(jr);
            jr_skip_ws(jr);
            c = jr_peek(jr);
            if (c == '}') {
                /* Stop cleanly on trailing comma (strict RFC 8259). */
                break;
            }
        }
        first = false;

        if (c != '"') {
            break;
        }

        size_t key_len = 0u;
        JsonStrResult kres = jr_read_string(jr, s_key_buf, sizeof(s_key_buf), &key_len);
        if (kres == STR_SYNTAX) {
            break;
        }

        jr_skip_ws(jr);
        if (jr_next(jr) != ':') {
            break;
        }
        jr_skip_ws(jr);

        int vc = jr_peek(jr);
        if (vc != '"') {
            /* Safely skip non-string values (e.g. metadata numbers/booleans/objects/arrays) */
            if (!jr_skip_value(jr)) {
                break;
            }
            continue;
        }

        /* Decode value directly into s_ov_pool + pool_pos; rollback on miss, overflow, or invalid fmt */
        size_t avail = (pool_pos < sizeof(s_ov_pool)) ? (sizeof(s_ov_pool) - pool_pos) : 0u;
        size_t val_len = 0u;
        JsonStrResult vres = jr_read_string(jr,
                                            (avail > 0u) ? (s_ov_pool + pool_pos) : NULL,
                                            avail,
                                            &val_len);
        if (vres == STR_SYNTAX) {
            break;
        }
        if (kres != STR_OK || vres != STR_OK || val_len == 0u) {
            continue; /* Rollback implicitly by not advancing pool_pos */
        }

        size_t str_idx = 0u;
        if (!find_key_index(s_key_buf, &str_idx)) {
            continue; /* Unknown key: rollback pool_pos */
        }

        /* Runtime printf placeholder safety check against fallback language string */
        const char* ref_str = s_table->tables[s_table->fallback_lang_index][str_idx];
        const char* cand_str = s_ov_pool + pool_pos;
        if (ref_str && !ctr_i18n_fmt_compatible(ref_str, cand_str)) {
            continue; /* Reject mismatched placeholders to prevent ARM11 crash */
        }

        if (s_ov_ptrs[str_idx] == NULL) {
            loaded++;
        }
        s_ov_ptrs[str_idx] = cand_str;
        pool_pos += val_len + 1u;
    }

    return loaded;
}

static size_t load_override_file_internal(const char* lang_code) {
    if (!s_table || !build_override_path(lang_code)) {
        clear_overrides();
        return 0u;
    }
    FILE* fp = fopen(s_path_buf, "rb");
    if (!fp) {
        clear_overrides();
        return 0u;
    }
    JsonReader jr;
    jr_init_file(&jr, fp);
    size_t loaded = parse_override_stream(&jr);
    fclose(fp);
    return loaded;
}

/* ============================================================================
 * Public API
 * ============================================================================ */

bool ctr_i18n_init(const CtrI18nTable* table, const char* override_dir) {
    s_table = NULL;
    s_lang = 0u;
    copy_str(s_active_code, sizeof(s_active_code), "en");
    s_override_dir[0] = '\0';
    clear_overrides();

    if (!table ||
        table->lang_count == 0u ||
        table->str_count == 0u ||
        table->str_count > CTR_I18N_MAX_STRINGS ||
        table->fallback_lang_index >= table->lang_count ||
        !table->lang_codes ||
        !table->keys ||
        !table->tables) {
        return false;
    }

    for (size_t i = 0u; i < table->lang_count; ++i) {
        if (!table->lang_codes[i] || !table->tables[i]) {
            return false;
        }
    }

    s_table = table;
    s_lang = table->fallback_lang_index;
    copy_str(s_active_code, sizeof(s_active_code), table->lang_codes[s_lang]);
    ctr_i18n_set_override_dir(override_dir);
    (void)load_override_file_internal(s_active_code);
    return true;
}

void ctr_i18n_set_override_dir(const char* override_dir) {
    if (!override_dir || override_dir[0] == '\0') {
        s_override_dir[0] = '\0';
        return;
    }
    copy_str(s_override_dir, sizeof(s_override_dir), override_dir);
}

const char* ctr_i18n_override_dir(void) {
    return s_override_dir;
}

bool ctr_i18n_set_lang(size_t lang_index) {
    if (!s_table || lang_index >= s_table->lang_count) {
        return false;
    }
    s_lang = lang_index;
    copy_str(s_active_code, sizeof(s_active_code), s_table->lang_codes[lang_index]);
    (void)load_override_file_internal(s_active_code);
    return true;
}

size_t ctr_i18n_get_lang(void) {
    return s_lang;
}

size_t ctr_i18n_lang_count(void) {
    return s_table ? s_table->lang_count : 0u;
}

const char* ctr_i18n_lang_code(size_t lang_index) {
    if (!s_table || lang_index >= s_table->lang_count) {
        return "en";
    }
    return s_table->lang_codes[lang_index];
}

static bool find_builtin_lang(const char* norm_code, size_t* out_idx) {
    if (!s_table || !norm_code) {
        return false;
    }
    for (size_t i = 0u; i < s_table->lang_count; ++i) {
        char builtin_norm[CTR_I18N_CODE_MAX];
        ctr_i18n_normalize_code(s_table->lang_codes[i], builtin_norm, sizeof(builtin_norm));
        if (ascii_streq_ci(builtin_norm, norm_code)) {
            *out_idx = i;
            return true;
        }
    }
    return false;
}

static bool try_activate_normalized(const char* norm) {
    size_t idx = 0u;
    if (find_builtin_lang(norm, &idx)) {
        return ctr_i18n_set_lang(idx);
    }

    /* Community language pack: check if override file exists before mutating active state */
    if (!build_override_path(norm)) {
        return false;
    }
    FILE* fp = fopen(s_path_buf, "rb");
    if (!fp) {
        return false;
    }

    JsonReader jr;
    jr_init_file(&jr, fp);
    size_t loaded = parse_override_stream(&jr);
    fclose(fp);

    if (loaded == 0u) {
        /* Restore previous language's overrides so failed switch leaves state intact */
        (void)load_override_file_internal(s_active_code);
        return false;
    }

    s_lang = s_table->fallback_lang_index;
    copy_str(s_active_code, sizeof(s_active_code), norm);
    return true;
}

bool ctr_i18n_set_by_code(const char* lang_code) {
    if (!s_table || !lang_code || lang_code[0] == '\0') {
        return false;
    }

    /* Reject path traversal or malformed inputs before mutating state */
    if (strchr(lang_code, '/') != NULL || strchr(lang_code, '\\') != NULL || strstr(lang_code, "..") != NULL) {
        return false;
    }

    /* Trim ASCII whitespace so e.g. " en " and " zh-CN " behave identically */
    while (*lang_code == ' ' || *lang_code == '\t' || *lang_code == '\r' || *lang_code == '\n') {
        ++lang_code;
    }
    size_t raw_len = strlen(lang_code);
    while (raw_len > 0u && (lang_code[raw_len - 1u] == ' ' || lang_code[raw_len - 1u] == '\t' ||
                            lang_code[raw_len - 1u] == '\r' || lang_code[raw_len - 1u] == '\n')) {
        --raw_len;
    }
    if (raw_len == 0u || raw_len >= CTR_I18N_CODE_MAX) {
        return false;
    }
    char trimmed[CTR_I18N_CODE_MAX];
    memcpy(trimmed, lang_code, raw_len);
    trimmed[raw_len] = '\0';

    char norm[CTR_I18N_CODE_MAX];
    ctr_i18n_normalize_code(trimmed, norm, sizeof(norm));

    /* If trimmed was invalid garbage that normalized to "en", only match "en" if trimmed meant English */
    if (strcmp(norm, "en") == 0) {
        bool raw_is_en = ascii_streq_ci(trimmed, "en") ||
                         ascii_streq_ci(trimmed, "en-us") ||
                         ascii_streq_ci(trimmed, "en_us") ||
                         ascii_streq_ci(trimmed, "en-gb") ||
                         ascii_streq_ci(trimmed, "en_gb") ||
                         ascii_streq_ci(trimmed, "en-au") ||
                         ascii_streq_ci(trimmed, "en_au");
        if (!raw_is_en) {
            return false;
        }
    }

    /* 1. Try exact match (built-in or SD override pack) */
    if (try_activate_normalized(norm)) {
        return true;
    }

    /* 2. Reasonable BCP-47 primary-subtag downgrade (e.g. fr-CA -> fr, es-MX -> es, pt-BR -> pt).
     * Never silently cross-downgrade Chinese scripts (zh-CN <-> zh-TW). */
    const char* dash = strchr(norm, '-');
    if (dash != NULL) {
        size_t base_len = (size_t)(dash - norm);
        if (base_len >= 2u && base_len < CTR_I18N_CODE_MAX) {
            char base[CTR_I18N_CODE_MAX];
            memcpy(base, norm, base_len);
            base[base_len] = '\0';
            if (!ascii_streq_ci(base, "zh")) {
                return try_activate_normalized(base);
            }
        }
    }

    return false;
}

size_t ctr_i18n_next_lang(void) {
    if (!s_table || s_table->lang_count == 0u) {
        return 0u;
    }
    size_t next = (s_lang + 1u) % s_table->lang_count;
    (void)ctr_i18n_set_lang(next);
    return s_lang;
}

const char* ctr_i18n_active_code(void) {
    return s_active_code;
}

const char* ctr_i18n_tr(uint32_t id) {
    if (!s_table || (size_t)id >= s_table->str_count) {
        return "";
    }
    if (s_ov_ptrs[id] && s_ov_ptrs[id][0] != '\0') {
        return s_ov_ptrs[id];
    }
    const char* s = s_table->tables[s_lang][id];
    if (!s || s[0] == '\0') {
        s = s_table->tables[s_table->fallback_lang_index][id];
    }
    return s ? s : "";
}

size_t ctr_i18n_load_override(const char* lang_code) {
    if (!s_table || !lang_code || lang_code[0] == '\0') {
        clear_overrides();
        return 0u;
    }
    if (strchr(lang_code, '/') != NULL || strchr(lang_code, '\\') != NULL || strstr(lang_code, "..") != NULL) {
        /* Reject path traversal without clobbering active overrides */
        return 0u;
    }
    return load_override_file_internal(lang_code);
}

size_t ctr_i18n_load_override_mem(const char* json, size_t len) {
    if (!s_table || !json || len == 0u) {
        clear_overrides();
        return 0u;
    }
    JsonReader jr;
    jr_init_mem(&jr, json, len);
    return parse_override_stream(&jr);
}

/* =========================================================================
 * Renderer-Agnostic Language Glyph Probing
 * ========================================================================= */

size_t ctr_i18n_probe_codepoints(const char* lang_code, const uint32_t** out_codepoints) {
    static const uint32_t k_zh_cn[] = { 0x8BBEu, 0x8FD9u, 0x4EECu };          /* 设 / 这 / 们 */
    static const uint32_t k_zh_tw[] = { 0x55CEu, 0x5011u, 0x5E6Bu, 0x6A94u }; /* 嗎 / 們 / 幫 / 檔 */
    static const uint32_t k_ko[]    = { 0xD55Cu, 0xAE00u, 0xC124u };          /* 한 / 글 / 설 */
    static const uint32_t k_ja[]    = { 0x3042u, 0x306Eu, 0x30F3u };          /* あ / の / ン */
    static const uint32_t k_ru[]    = { 0x0414u, 0x0416u, 0x042Fu };          /* Д / Ж / Я */

    char norm[CTR_I18N_CODE_MAX];
    ctr_i18n_normalize_code(lang_code, norm, sizeof(norm));

    const uint32_t* cps = NULL;
    size_t count = 0u;

    if (strcmp(norm, "zh-CN") == 0) {
        cps   = k_zh_cn;
        count = sizeof(k_zh_cn) / sizeof(k_zh_cn[0]);
    } else if (strcmp(norm, "zh-TW") == 0) {
        cps   = k_zh_tw;
        count = sizeof(k_zh_tw) / sizeof(k_zh_tw[0]);
    } else if (strcmp(norm, "ko") == 0) {
        cps   = k_ko;
        count = sizeof(k_ko) / sizeof(k_ko[0]);
    } else if (strcmp(norm, "ja") == 0) {
        cps   = k_ja;
        count = sizeof(k_ja) / sizeof(k_ja[0]);
    } else if (strcmp(norm, "ru") == 0) {
        cps   = k_ru;
        count = sizeof(k_ru) / sizeof(k_ru[0]);
    }

    if (out_codepoints) {
        *out_codepoints = cps;
    }
    return count;
}

bool ctr_i18n_font_supports_lang_cb(const char* lang_code,
                                    CtrI18nHasGlyphFn has_glyph,
                                    void* user_ctx) {
    if (!has_glyph) {
        return false;
    }

    const uint32_t* cps = NULL;
    size_t count = ctr_i18n_probe_codepoints(lang_code, &cps);
    for (size_t i = 0u; i < count; ++i) {
        if (!has_glyph(cps[i], user_ctx)) {
            return false;
        }
    }
    return true;
}
