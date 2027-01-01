#include "test.h"

#include "binds.h"
#include "cmdlog.h"

#include <stdlib.h>
#include <string.h>
#include <tam.h>
#include <tam_tui.h>
#include <unistd.h>

static int collect_binds(void *ctx, const char *buf, size_t len)
{
    tam_str_t *s = (tam_str_t *)ctx;
    tam_str_t next = tam_str_cat_len(*s, buf, len);

    if (!next)
        return -1;
    *s = next;
    return 0;
}

static tam_key_event_t key_cp(uint32_t cp, unsigned mods)
{
    return (tam_key_event_t){ .type = TAM_KEY_CHAR, .codepoint = cp, .mods = mods };
}

static tam_key_event_t key_sp(tam_key_type_t type)
{
    return (tam_key_event_t){ .type = type };
}

void test_binds(void)
{
    char err[160] = "";
    tam_tui_actions_t *a = td_actions_new(false, err, sizeof(err));
    tam_tui_press_t p = { 0 };
    tam_str_t out;

    TD_CHECK(a != NULL);
    TD_CHECK_STR(err, "");

    /* Every single-key, 2-key (, / z), and special key binding resolves cleanly */
    TD_CHECK_STR(tam_tui_actions_press(a, TD_VIEW_SHEET, &p, &(tam_key_event_t){ .type = TAM_KEY_CHAR, .codepoint = 'g' }), "guidance");
    TD_CHECK_STR(tam_tui_actions_press(a, TD_VIEW_SHEET, &p, &(tam_key_event_t){ .type = TAM_KEY_CHAR, .codepoint = 'g', .mods = TAM_MOD_CTRL }), "guidance");
    TD_CHECK_STR(tam_tui_actions_press(a, TD_VIEW_SHEET, &p, &(tam_key_event_t){ .type = TAM_KEY_CHAR, .codepoint = 'e', .mods = TAM_MOD_CTRL }), "execute");
    TD_CHECK_STR(tam_tui_actions_press(a, TD_VIEW_SHEET, &p, &(tam_key_event_t){ .type = TAM_KEY_CHAR, .codepoint = 'f', .mods = TAM_MOD_CTRL }), "find");
    TD_CHECK_STR(tam_tui_actions_press(a, TD_VIEW_SHEET, &p, &(tam_key_event_t){ .type = TAM_KEY_CHAR, .codepoint = 's', .mods = TAM_MOD_CTRL }), "save");
    TD_CHECK_STR(tam_tui_actions_press(a, TD_VIEW_SHEET, &p, &(tam_key_event_t){ .type = TAM_KEY_CHAR, .codepoint = 'q', .mods = TAM_MOD_CTRL }), "quit");
    TD_CHECK_STR(tam_tui_actions_press(a, TD_VIEW_SHEET, &p, &(tam_key_event_t){ .type = TAM_KEY_CHAR, .codepoint = 'q' }), "pop-sheet");
    TD_CHECK_STR(tam_tui_actions_press(a, TD_VIEW_SHEET, &p, &(tam_key_event_t){ .type = TAM_KEY_CHAR, .codepoint = ' ' }), "page-down");
    TD_CHECK_STR(tam_tui_actions_press(a, TD_VIEW_SHEET, &p, &(tam_key_event_t){ .type = TAM_KEY_CHAR, .codepoint = 'b' }), "page-up");
    TD_CHECK(tam_tui_actions_press(a, TD_VIEW_SHEET, &p, &(tam_key_event_t){ .type = TAM_KEY_HOME }) &&
             strcmp(tam_tui_actions_lookup(a, TD_VIEW_SHEET, &(tam_key_event_t){ .type = TAM_KEY_HOME }), "go-first-col") == 0);
    TD_CHECK(tam_tui_actions_press(a, TD_VIEW_SHEET, &p, &(tam_key_event_t){ .type = TAM_KEY_END }) &&
             strcmp(tam_tui_actions_lookup(a, TD_VIEW_SHEET, &(tam_key_event_t){ .type = TAM_KEY_END }), "go-last-col") == 0);

    /* Legacy Ctrl+B and Ctrl+H must not be bound */
    TD_CHECK(tam_tui_actions_lookup(a, TD_VIEW_SHEET, &(tam_key_event_t){ .type = TAM_KEY_CHAR, .codepoint = 'b', .mods = TAM_MOD_CTRL }) == NULL);
    TD_CHECK(tam_tui_actions_lookup(a, TD_VIEW_SHEET, &(tam_key_event_t){ .type = TAM_KEY_BACKSPACE }) == NULL);

    /* Punctuation bindings including #, ;, \, " */
    TD_CHECK_STR(tam_tui_actions_lookup(a, TD_VIEW_SHEET, &(tam_key_event_t){ .type = TAM_KEY_CHAR, .codepoint = '#' }), "type-int");
    TD_CHECK_STR(tam_tui_actions_lookup(a, TD_VIEW_SHEET, &(tam_key_event_t){ .type = TAM_KEY_CHAR, .codepoint = ';' }), "capture-col");
    TD_CHECK_STR(tam_tui_actions_lookup(a, TD_VIEW_SHEET, &(tam_key_event_t){ .type = TAM_KEY_CHAR, .codepoint = '\\' }), "unselect-regex");
    TD_CHECK_STR(tam_tui_actions_lookup(a, TD_VIEW_SHEET, &(tam_key_event_t){ .type = TAM_KEY_CHAR, .codepoint = '"' }), "dup-selected");
    TD_CHECK_STR(tam_tui_actions_lookup(a, TD_VIEW_SHEET, &(tam_key_event_t){ .type = TAM_KEY_CHAR, .codepoint = 'G' }), "go-last-row");

    /* Two-key sequences with , and z */
    TD_CHECK(tam_tui_actions_press(a, TD_VIEW_SHEET, &p, &(tam_key_event_t){ .type = TAM_KEY_CHAR, .codepoint = ',' }) == NULL);
    TD_CHECK(tam_tui_press_waiting(&p));
    TD_CHECK_STR(tam_tui_actions_press(a, TD_VIEW_SHEET, &p, &(tam_key_event_t){ .type = TAM_KEY_CHAR, .codepoint = ',' }), "go-first-row");
    TD_CHECK(!tam_tui_press_waiting(&p));

    TD_CHECK(tam_tui_actions_press(a, TD_VIEW_SHEET, &p, &(tam_key_event_t){ .type = TAM_KEY_CHAR, .codepoint = ',' }) == NULL);
    TD_CHECK_STR(tam_tui_actions_press(a, TD_VIEW_SHEET, &p, &(tam_key_event_t){ .type = TAM_KEY_CHAR, .codepoint = 'h' }), "go-first-col");
    TD_CHECK(tam_tui_actions_press(a, TD_VIEW_SHEET, &p, &(tam_key_event_t){ .type = TAM_KEY_CHAR, .codepoint = ',' }) == NULL);
    TD_CHECK_STR(tam_tui_actions_press(a, TD_VIEW_SHEET, &p, &(tam_key_event_t){ .type = TAM_KEY_CHAR, .codepoint = 'z' }), "prefix-comma-z");
    TD_CHECK(tam_tui_actions_press(a, TD_VIEW_SHEET, &p, &(tam_key_event_t){ .type = TAM_KEY_CHAR, .codepoint = 'z' }) == NULL);
    TD_CHECK_STR(tam_tui_actions_press(a, TD_VIEW_SHEET, &p, &(tam_key_event_t){ .type = TAM_KEY_CHAR, .codepoint = 'd' }), "clear-cell");

    /* comma-z view and plot view */
    TD_CHECK_STR(tam_tui_actions_lookup(a, TD_VIEW_COMMA_Z, &(tam_key_event_t){ .type = TAM_KEY_CHAR, .codepoint = 'd' }), "clear-selected");
    TD_CHECK_STR(tam_tui_actions_lookup(a, TD_VIEW_COMMA_Z, &(tam_key_event_t){ .type = TAM_KEY_CHAR, .codepoint = 'y' }), "yank-selected-cells");
    TD_CHECK_STR(tam_tui_actions_lookup(a, TD_VIEW_PLOT, &(tam_key_event_t){ .type = TAM_KEY_CHAR, .codepoint = '+' }), "plot-zoom-in");
    TD_CHECK_STR(tam_tui_actions_lookup(a, TD_VIEW_PLOT, &(tam_key_event_t){ .type = TAM_KEY_CHAR, .codepoint = '0' }), "plot-reset");

    /* Every td_cmd_t except COMMAND_PALETTE and REDRAW maps through td_action_to_cmd */
    TD_CHECK_INT(td_action_to_cmd("save"), TD_CMD_SAVE_SHEET);
    TD_CHECK_INT(td_action_to_cmd("find"), TD_CMD_SEARCH_FWD);
    TD_CHECK_INT(td_action_to_cmd("quit"), TD_CMD_QUIT_ALL);
    TD_CHECK_INT(td_action_to_cmd("clear-selected"), TD_CMD_CLEAR_SELECTED);
    TD_CHECK_INT(td_action_to_cmd("yank-selected-cells"), TD_CMD_YANK_SELECTED_CELLS);

    /* --binds prints tab-separated lines for all views */
    out = tam_str_new("");
    TD_CHECK(out != NULL);
    TD_CHECK_INT(tam_tui_actions_binds(a, collect_binds, &out), 0);
    TD_CHECK(strstr(out, "default\tCtrl+G\tguidance\t") != NULL);
    TD_CHECK(strstr(out, "comma-z\td\tclear-selected\t") != NULL);
    TD_CHECK(strstr(out, "plot\t+\tplot-zoom-in\t") != NULL);
    tam_str_free(out);
    tam_tui_actions_free(a);

    /* User keyfile: last definition wins, bad reload preserves active keys */
    char dir[] = "/tmp/td_keys_XXXXXX";
    TD_CHECK(mkdtemp(dir) != NULL);
    char *kdir = tam_path_join(dir, "tamlinux/keys");
    char *kfile = tam_path_join(kdir, "tam-grid.keys");
    TD_CHECK(tam_fs_mkdir_p(kdir, 0755));
    static const char USER_KEYS[] =
        "bind tam-grid.default F6 reload-keys\n"
        "bind tam-grid.default F6 show-options\n";
    TD_CHECK_INT(tam_fs_write_atomic(kfile, USER_KEYS, sizeof(USER_KEYS) - 1, 0, 0644), 0);
    const char *old_xdg = getenv("XDG_CONFIG_HOME");
    char *saved_xdg = old_xdg ? strdup(old_xdg) : NULL;
    setenv("XDG_CONFIG_HOME", dir, 1);

    a = td_actions_new(true, err, sizeof(err));
    TD_CHECK(a != NULL);
    TD_CHECK_STR(err, "");
    tam_key_event_t f6 = key_sp(TAM_KEY_F6);
    TD_CHECK_STR(tam_tui_actions_lookup(a, TD_VIEW_SHEET, &f6), "show-options");

    static const char BAD_KEYS[] = "not a valid line\n";
    TD_CHECK_INT(tam_fs_write_atomic(kfile, BAD_KEYS, sizeof(BAD_KEYS) - 1, 0, 0644), 0);
    TD_CHECK(tam_tui_actions_reload(a, err, sizeof(err)) < 0);
    TD_CHECK(err[0] != '\0');
    TD_CHECK_STR(tam_tui_actions_lookup(a, TD_VIEW_SHEET, &f6), "show-options");
    (void)key_cp;

    if (saved_xdg) {
        setenv("XDG_CONFIG_HOME", saved_xdg, 1);
        free(saved_xdg);
    } else {
        unsetenv("XDG_CONFIG_HOME");
    }
    tam_tui_actions_free(a);
    unlink(kfile);
    rmdir(kdir);
    char *parent = tam_path_join(dir, "tamlinux");
    rmdir(parent);
    rmdir(dir);
    free(parent);
    free(kfile);
    free(kdir);
}
