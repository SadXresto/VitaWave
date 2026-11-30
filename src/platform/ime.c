#include "platform/ime.h"

#include "core/log.h"
#include "core/util.h"

#include <string.h>

#include <psp2/common_dialog.h>
#include <psp2/ime_dialog.h>
#include <psp2/sysmodule.h>

#define IME_MAX_CHARS 96

static bool        s_active = false;
static bool        s_module_tried = false;
static SceWChar16  s_buf[IME_MAX_CHARS + 1];
static SceWChar16  s_initial[IME_MAX_CHARS + 1];
static SceWChar16  s_title[SCE_IME_DIALOG_MAX_TITLE_LENGTH];

void ime_init(void) {
    if (s_module_tried) return;
    s_module_tried = true;
    int rc = sceSysmoduleLoadModule(SCE_SYSMODULE_IME);
    // A negative result usually means "already loaded", which is fine.
    LOGI("ime: module load 0x%08X", (unsigned)rc);
}

// --- UTF-8 <-> UTF-16 (BMP only, which is all maxTextLength 96 needs) ------
static int utf8_to_utf16(const char *src, SceWChar16 *dst, int max) {
    int n = 0;
    const unsigned char *p = (const unsigned char *)(src ? src : "");
    while (*p && n < max) {
        unsigned int cp;
        int extra;
        if (*p < 0x80) {
            cp = *p;
            extra = 0;
        } else if ((*p & 0xE0) == 0xC0) {
            cp = *p & 0x1Fu;
            extra = 1;
        } else if ((*p & 0xF0) == 0xE0) {
            cp = *p & 0x0Fu;
            extra = 2;
        } else if ((*p & 0xF8) == 0xF0) {
            cp = *p & 0x07u;
            extra = 3;
        } else {
            ++p;
            continue;
        }
        bool ok = true;
        for (int i = 1; i <= extra; ++i) {
            if ((p[i] & 0xC0) != 0x80) {
                ok = false;
                break;
            }
            cp = (cp << 6) | (p[i] & 0x3Fu);
        }
        if (!ok) {
            ++p;
            continue;
        }
        // Surrogate pairs would need two units; the dialog only accepts BMP.
        dst[n++] = (SceWChar16)(cp > 0xFFFF ? 0xFFFD : cp);
        p += extra + 1;
    }
    dst[n] = 0;
    return n;
}

static int utf16_to_utf8(const SceWChar16 *src, char *dst, int cap) {
    int o = 0;
    if (!dst || cap <= 0) return 0;
    for (int i = 0; src[i] && o + 4 < cap; ++i) {
        unsigned int cp = src[i];
        if (cp < 0x80) {
            dst[o++] = (char)cp;
        } else if (cp < 0x800) {
            dst[o++] = (char)(0xC0 | (cp >> 6));
            dst[o++] = (char)(0x80 | (cp & 0x3F));
        } else {
            dst[o++] = (char)(0xE0 | (cp >> 12));
            dst[o++] = (char)(0x80 | ((cp >> 6) & 0x3F));
            dst[o++] = (char)(0x80 | (cp & 0x3F));
        }
    }
    dst[o] = '\0';
    return o;
}

bool ime_open(const char *title, const char *initial, int max_chars) {
    if (s_active) return false;
    if (max_chars <= 0 || max_chars > IME_MAX_CHARS) max_chars = IME_MAX_CHARS;
    utf8_to_utf16(title ? title : "Enter text", s_title,
                  SCE_IME_DIALOG_MAX_TITLE_LENGTH - 1);
    utf8_to_utf16(initial ? initial : "", s_initial, max_chars);
    s_buf[0] = 0;

    SceImeDialogParam param;
    sceImeDialogParamInit(&param);
    param.supportedLanguages = SCE_IME_LANGUAGE_ENGLISH | SCE_IME_LANGUAGE_ENGLISH_GB;
    param.languagesForced = 1;
    param.type = 0;   // default keyboard layout
    param.option = 0;
    param.dialogMode = SCE_IME_DIALOG_DIALOG_MODE_WITH_CANCEL;
    param.textBoxMode = SCE_IME_DIALOG_TEXTBOX_MODE_WITH_CLEAR;
    param.title = s_title;
    param.maxTextLength = (SceUInt32)max_chars;
    param.initialText = s_initial;
    param.inputTextBuffer = s_buf;

    int rc = sceImeDialogInit(&param);
    if (rc < 0) {
        LOGE("sceImeDialogInit failed: 0x%08X", (unsigned)rc);
        return false;
    }
    s_active = true;
    LOGI("ime: dialog opened (%s)", title ? title : "text");
    return true;
}

bool ime_active(void) { return s_active; }

int ime_poll(char *out, int out_len) {
    if (!s_active) return 0;
    SceCommonDialogStatus st = sceImeDialogGetStatus();
    if (st == SCE_COMMON_DIALOG_STATUS_RUNNING || st == SCE_COMMON_DIALOG_STATUS_NONE) return 0;

    SceImeDialogResult res;
    memset(&res, 0, sizeof res);
    int rc = sceImeDialogGetResult(&res);
    bool accepted = (rc >= 0) && (res.button == SCE_IME_DIALOG_BUTTON_ENTER);
    if (accepted && out && out_len > 0) utf16_to_utf8(s_buf, out, out_len);

    sceImeDialogTerm();
    s_active = false;
    LOGI("ime: closed (%s)", accepted ? "confirmed" : "cancelled");
    return accepted ? 1 : -1;
}
