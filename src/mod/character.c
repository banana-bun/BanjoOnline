/* Live character-swap menu.
 *
 * Press D-pad Left during gameplay to open the character selector, pick any character, and swap
 * models immediately without restarting. The chosen asset ID is also exposed via
 * character_get_model_id() so main.c can replicate it to other players' puppets.
 */

#include "modding.h"
#include "functions.h"
#include "variables.h"
#include "recomputils.h"
#include "recompconfig.h"
#include "recompui.h"

#include "character.h"

extern int bakey_pressed(s32 button);
extern void baModel_set(enum asset_e asset_id);
extern enum asset_e baModel_getModelId(void);
extern void baModel_updateModel(void);
extern void *assetcache_get(enum asset_e asset_id);
extern void assetcache_release(void *ptr);
extern void func_8033A45C(s32 segment, s32 frame);

typedef struct {
    const char *name;
    u32 model_id;
} CharacterOption;

static const CharacterOption k_characters[] = {
    { "Default (Banjo)",  0u },
    { "Banjo & Kazooie",  ASSET_34E_MODEL_BANJOKAZOOIE_HIGH_POLY },
    { "Termite",          ASSET_34F_MODEL_BANJO_TERMITE },
    { "Pumpkin",          ASSET_36F_MODEL_BANJO_PUMPKIN },
    { "Walrus",           ASSET_359_MODEL_BANJO_WALRUS },
    { "Crocodile",        ASSET_374_MODEL_BANJO_CROC },
    { "Bee",              ASSET_362_MODEL_BANJO_BEE },
    { "Mumbo Jumbo",      ASSET_3C6_MODEL_MUMBO },
    { "Bottles",          ASSET_387_MODEL_BOTTLES },
    { "Boggy",            ASSET_38A_MODEL_BOGGY_1 },
    { "Conga",            ASSET_35C_MODEL_CONGA },
    { "Chimpy",           ASSET_35D_MODEL_CHIMPY },
    { "Blubber",          ASSET_370_MODEL_BLUBBER },
    { "Yellow Jinjo",     ASSET_3BB_MODEL_JINJO_YELLOW },
    { "Orange Jinjo",     ASSET_3BC_MODEL_JINJO_ORANGE },
    { "Blue Jinjo",       ASSET_3C0_MODEL_JINJO_BLUE },
    { "Pink Jinjo",       ASSET_3C1_MODEL_JINJO_PINK },
    { "Green Jinjo",      ASSET_3C2_MODEL_JINJO_GREEN },
};

#define CHARACTER_COUNT (sizeof(k_characters) / sizeof(k_characters[0]))

static u32 s_selected_idx = 0;
static u32 s_last_config_idx = 0xFFFFFFFFu;
static u32 s_was_custom = 0;
static s32 s_pending_idx = -1;

static RecompuiContext s_char_ctx = 0;
static RecompuiResource s_char_status = 0;
static u32 s_char_built = 0;
static u32 s_char_open = 0;

static void close_menu(void) {
    s_char_open = 0;
    recompui_set_context_captures_input(s_char_ctx, 0);
    recompui_hide_context(s_char_ctx);
}

static void apply_selection(u32 idx) {
    if (idx >= CHARACTER_COUNT) {
        idx = 0;
    }
    s_selected_idx = idx;
    u32 model_id = k_characters[idx].model_id;

    if (model_id == 0) {
        if (s_was_custom) {
            baModel_updateModel();
            s_was_custom = 0;
        }
        if (s_char_status != 0) {
            recompui_open_context(s_char_ctx);
            recompui_set_text(s_char_status, "Active: Default (Banjo)");
            recompui_close_context(s_char_ctx);
        }
        return;
    }

    void *bin = assetcache_get((enum asset_e)model_id);
    if (bin != NULL) {
        assetcache_release(bin);
        if (baModel_getModelId() != (enum asset_e)model_id) {
            baModel_set((enum asset_e)model_id);
        }
        s_was_custom = 1;
        if (s_char_status != 0) {
            recompui_open_context(s_char_ctx);
            recompui_set_text(s_char_status, k_characters[idx].name);
            recompui_close_context(s_char_ctx);
        }
    } else if (s_char_status != 0) {
        recompui_open_context(s_char_ctx);
        recompui_set_text(s_char_status, "Selected (model unavailable in this map)");
        recompui_close_context(s_char_ctx);
    }
}

static void on_character_button(RecompuiResource resource, const RecompuiEventData *event,
                                void *userdata) {
    (void)resource;
    if (event->type != UI_EVENT_CLICK) {
        return;
    }
    /* Defer applying and closing to character_update(): recompui dispatches callbacks with the
     * context already open, so opening/hiding it here would fail with "already open". */
    s_pending_idx = (s32)(u32)userdata;
}

static void build_menu(void) {
    s_char_ctx = recompui_create_context();
    recompui_open_context(s_char_ctx);

    RecompuiResource root = recompui_context_root(s_char_ctx);
    recompui_set_position(root, POSITION_ABSOLUTE);
    recompui_set_left(root, 24.0f, UNIT_DP);
    recompui_set_top(root, 24.0f, UNIT_DP);
    recompui_set_padding(root, 16.0f, UNIT_DP);
    recompui_set_display(root, DISPLAY_FLEX);
    recompui_set_flex_direction(root, FLEX_DIRECTION_COLUMN);
    recompui_set_row_gap(root, 8.0f, UNIT_DP);
    recompui_set_min_width(root, 460.0f, UNIT_DP);

    RecompuiColor bg = { 16, 20, 28, 225 };
    recompui_set_background_color(root, &bg);

    recompui_create_label(s_char_ctx, root, "Character Select (D-Pad Left / B to close)",
                          LABELSTYLE_LARGE);
    s_char_status = recompui_create_label(s_char_ctx, root, "Active: Default (Banjo)",
                                          LABELSTYLE_SMALL);

    /* Two columns of buttons so the list fits comfortably on screen. */
    for (u32 i = 0; i < CHARACTER_COUNT; i += 2u) {
        RecompuiResource row = recompui_create_element(s_char_ctx, root);
        recompui_set_display(row, DISPLAY_FLEX);
        recompui_set_flex_direction(row, FLEX_DIRECTION_ROW);
        recompui_set_column_gap(row, 8.0f, UNIT_DP);

        for (u32 col = 0; col < 2u && (i + col) < CHARACTER_COUNT; col++) {
            u32 idx = i + col;
            RecompuiResource btn = recompui_create_button(
                s_char_ctx, row, k_characters[idx].name,
                idx == 0 ? BUTTONSTYLE_PRIMARY : BUTTONSTYLE_SECONDARY);
            recompui_set_min_width(btn, 210.0f, UNIT_DP);
            recompui_register_callback(btn, on_character_button, (void *)idx);
        }
    }

    recompui_close_context(s_char_ctx);
    s_char_built = 1;
}

void character_update(void) {
    if (!s_char_built) {
        build_menu();
    }

    if (s_pending_idx >= 0) {
        u32 idx = (u32)s_pending_idx;
        s_pending_idx = -1;
        apply_selection(idx);
        close_menu();
    }

    /* Sync initial/changed config option from the Mods menu without overriding in-game swaps. */
    u32 cfg_idx = recomp_get_config_u32("character");
    if (cfg_idx != s_last_config_idx) {
        s_last_config_idx = cfg_idx;
        if (cfg_idx < CHARACTER_COUNT) {
            apply_selection(cfg_idx);
        }
    }

    /* Keep custom model applied across map loads / transformations. */
    u32 desired = k_characters[s_selected_idx].model_id;
    if (desired != 0) {
        void *bin = assetcache_get((enum asset_e)desired);
        if (bin != NULL) {
            assetcache_release(bin);
            if (baModel_getModelId() != (enum asset_e)desired) {
                baModel_set((enum asset_e)desired);
            }
            s_was_custom = 1;
        }
    }

    if (!s_char_open && bakey_pressed(BUTTON_D_LEFT)) {
        s_char_open = 1;
        recompui_show_context(s_char_ctx);
        recompui_set_context_captures_input(s_char_ctx, 1);
        return;
    }

    if (s_char_open && (bakey_pressed(BUTTON_D_LEFT) || bakey_pressed(BUTTON_B))) {
        close_menu();
    }
}

/* Populate default eye/texture segments for custom NPC models so their eyes aren't see-through. */
RECOMP_HOOK_RETURN("func_8029DD6C") void banjocoop_fix_npc_eyes(void) {
    if (k_characters[s_selected_idx].model_id != 0) {
        for (s32 seg = 1; seg <= 8; seg++) {
            func_8033A45C(seg, 1);
        }
    }
}

u32 character_get_model_id(void) {
    return k_characters[s_selected_idx].model_id;
}

u32 character_is_menu_open(void) {
    return s_char_open;
}
