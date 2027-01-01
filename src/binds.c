#include "binds.h"

#include <stdio.h>
#include <string.h>

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))
#define HINT TAM_TUI_HINT
#define MENU TAM_TUI_MENU

static const tam_tui_action_t SHEET_ACTIONS[] = {
    { "guidance",            "Guide",                             { "g", "Ctrl+G" }, HINT },
    { "pop-sheet",           "Close sheet",                       { "q" },           HINT },
    { "execute",             "Commands",                          { "Ctrl+E" },      HINT },
    { "quit",                "Quit all",                          { "Ctrl+Q", ", q" }, 0 },
    { "clear-screen",        "Redraw screen",                     { "Ctrl+L" },      0 },
    { "pause",               "Pause tam-grid",                    { "Ctrl+P" },      0 },
    { "reload-keys",         "Reload keys",                       { NULL },          0 },
    { "cancel",              "Cancel",                            { "Escape" },      0 },

    { "go-left",             "Move left one column",              { "Left", "h" },   0 },
    { "go-right",            "Move right one column",             { "Right", "l" },  0 },
    { "go-up",               "Move up one row",                   { "Up", "k" },     0 },
    { "go-down",             "Move down one row",                 { "Down", "j" },   0 },
    { "go-first-col",        "Jump to first visible column",      { "Home", ", h" }, 0 },
    { "go-last-col",         "Jump to last visible column",       { "End", ", l" },  0 },
    { "go-first-row",        "Jump to first row",                 { ", ,", ", k" },  0 },
    { "go-last-row",         "Jump to last row",                  { "G", ", j" },    0 },
    { "page-down",           "Scroll down one page",              { "PageDown", "Space" }, 0 },
    { "page-up",             "Scroll up one page",                { "PageUp", "b" }, 0 },
    { "next-value",          "Next distinct value in column",     { ">" },           0 },
    { "prev-value",          "Previous distinct value in column", { "<" },           0 },
    { "next-null",           "Next blank cell in column",         { "}" },           0 },
    { "prev-null",           "Previous blank cell in column",     { "{" },           0 },

    { "dive-row",            "Dive into current row",             { "Enter" },       MENU },
    { "edit-cell",           "Edit current cell",                 { "e" },           MENU },
    { "edit-selected",       "Set selected cells in column",      { ", e" },         0 },
    { "clear-cell",          "Clear current cell",                { "z d" },         0 },
    { "clear-selected",      "Clear selected cells in column",    { NULL },          0 },
    { "add-row",             "Insert blank row",                  { "a" },           0 },
    { "add-rows",            "Insert N blank rows",               { ", a" },         0 },
    { "add-col",             "Append blank column",               { "z a" },         0 },
    { "dup-row",             "Duplicate current row",             { ", \"" },        0 },
    { "dup-col",             "Duplicate current column",          { "z \"" },        0 },

    { "select-row",          "Select current row",                { "s" },           MENU },
    { "unselect-row",        "Unselect current row",              { "u" },           0 },
    { "toggle-row",          "Toggle row selection",              { "t" },           MENU },
    { "select-all",          "Select all rows",                   { ", s" },         0 },
    { "unselect-all",        "Unselect all rows",                 { ", u" },         0 },
    { "toggle-all",          "Invert selection of all rows",      { ", t" },         0 },
    { "select-regex",        "Select rows by regex in column",    { "|" },           0 },
    { "unselect-regex",      "Unselect rows by regex in column",  { "\\" },          0 },
    { "select-all-regex",    "Select rows by regex across cols",  { ", |" },         0 },
    { "unselect-all-regex",  "Unselect rows by regex across cols",{ ", \\" },        0 },

    { "find",                "Search forward in column",          { "Ctrl+F", "/" }, MENU },
    { "search-bwd",          "Search backward in column",         { "?" },           0 },
    { "search-all-fwd",      "Search forward across columns",     { ", /" },         0 },
    { "search-all-bwd",      "Search backward across columns",    { ", ?" },         0 },
    { "search-next",         "Jump to next search match",         { "n" },           0 },
    { "search-prev",         "Jump to previous search match",     { "N" },           0 },

    { "dup-selected",        "Duplicate selected rows to sheet",  { "\"" },          0 },
    { "delete-row",          "Delete current row",                { "d" },           MENU },
    { "delete-selected",     "Delete selected rows",              { ", d" },         0 },

    { "sort-asc",            "Sort ascending by column",          { "[" },           MENU },
    { "sort-desc",           "Sort descending by column",         { "]" },           MENU },
    { "sort-keys-asc",       "Sort ascending by key columns",     { ", [" },         0 },
    { "sort-keys-desc",      "Sort descending by key columns",    { ", ]" },         0 },

    { "move-col-left",       "Slide column left",                 { "H" },           0 },
    { "move-col-right",      "Slide column right",                { "L" },           0 },
    { "hide-col",            "Hide current column",               { "-" },           MENU },
    { "unhide-all-cols",     "Unhide all columns",                { ", v" },         0 },
    { "toggle-key-col",      "Pin or unpin key column",           { "!" },           MENU },
    { "autosize-col",        "Auto-fit column width",             { "_" },           MENU },
    { "autosize-all-cols",   "Auto-fit all column widths",        { ", _" },         0 },
    { "set-col-width",       "Set column width",                  { "z _" },         0 },
    { "rename-col",          "Rename current column",             { "^" },           MENU },

    { "type-any",            "Set column type to untyped",        { "z ~" },         0 },
    { "type-str",            "Set column type to string",         { "~" },           0 },
    { "type-int",            "Set column type to integer",        { "#" },           0 },
    { "type-float",          "Set column type to float",          { "%" },           0 },
    { "type-currency",       "Set column type to currency",       { "$" },           0 },
    { "type-date",           "Set column type to date",           { "@" },           0 },

    { "yank-row",            "Yank current row",                  { "y" },           0 },
    { "yank-selected",       "Yank selected rows",                { ", y" },         0 },
    { "yank-cell",           "Yank current cell",                 { "z y" },         MENU },
    { "yank-selected-cells", "Yank selected cells in column",     { NULL },          0 },
    { "paste-after",         "Paste after cursor",                { "p" },           0 },
    { "paste-before",        "Paste before cursor",               { "P" },           0 },
    { "paste-cell",          "Paste into current cell",           { "z p" },         MENU },
    { "undo",                "Undo last edit",                    { "U" },           MENU },
    { "redo",                "Redo last undone edit",             { "R" },           MENU },

    { "freq-col",            "Frequency table for column",        { "F" },           MENU },
    { "freq-keys",           "Frequency table for key columns",   { ", F" },         0 },
    { "add-aggregator",      "Attach column aggregator",          { "+" },           0 },
    { "calc-aggregator",     "Calculate one-off aggregator",      { "z +" },         0 },
    { "describe-sheet",      "Open Describe summary sheet",       { "I" },           0 },
    { "pivot-sheet",         "Pivot key columns on column",       { "W" },           0 },
    { "melt-sheet",          "Melt non-key columns into rows",    { "M" },           0 },
    { "join-sheets",         "Join top two sheets",               { "&" },           0 },

    { "addcol-expr",         "Add computed expression column",    { "=" },           0 },
    { "setcol-expr",         "Set selected cells by expression",  { ", =" },         0 },
    { "split-col",           "Split column by delimiter",         { ":" },           0 },
    { "capture-col",         "Split column by regex captures",    { ";" },           0 },

    { "show-sheets",         "Open Sheets metasheet",             { "S" },           MENU },
    { "show-all-sheets",     "Open all Sheets metasheet",         { ", S" },         0 },
    { "show-cols",           "Open Columns metasheet",            { "C" },           MENU },
    { "show-all-cols",       "Open all Columns metasheet",        { ", C" },         0 },
    { "show-options",        "Open Options metasheet",            { "O" },           MENU },
    { "show-cmdlog",         "Open Command Log sheet",            { "D" },           0 },
    { "show-help-sheet",     "Open tabular command sheet",        { NULL },          0 },

    { "plot-col",            "Plot current column",               { "." },           MENU },
    { "plot-all",            "Plot all numeric columns",          { ", ." },         0 },
    { "save",                "Save sheet",                        { "Ctrl+S" },      MENU },

    { "prefix-comma-z",      "Comma+z prefix (d clear, y yank)",  { ", z" },         0 },
};

static const tam_tui_action_t COMMA_Z_ACTIONS[] = {
    { "clear-selected",      "Clear selected cells in column",    { "d" },           0 },
    { "yank-selected-cells", "Yank selected cells in column",     { "y" },           0 },
};

static const tam_tui_action_t PLOT_ACTIONS[] = {
    { "plot-pan-left",       "Pan plot left",                     { "Left", "h" },   0 },
    { "plot-pan-right",      "Pan plot right",                    { "Right", "l" },  0 },
    { "plot-pan-up",         "Pan plot up",                       { "Up", "k" },     0 },
    { "plot-pan-down",       "Pan plot down",                     { "Down", "j" },   0 },
    { "plot-zoom-in",        "Zoom plot in",                      { "+", "=" },      0 },
    { "plot-zoom-out",       "Zoom plot out",                     { "-" },           0 },
    { "plot-reset",          "Reset plot view",                   { "0", "r" },      0 },
};

typedef struct {
    const char *id;
    td_cmd_t cmd;
} td_action_map_t;

static const td_action_map_t ACTION_MAP[] = {
    { "go-left",             TD_CMD_LEFT },
    { "go-right",            TD_CMD_RIGHT },
    { "go-up",               TD_CMD_UP },
    { "go-down",             TD_CMD_DOWN },
    { "go-first-col",        TD_CMD_FIRST_COL },
    { "go-last-col",         TD_CMD_LAST_COL },
    { "go-first-row",        TD_CMD_FIRST_ROW },
    { "go-last-row",         TD_CMD_LAST_ROW },
    { "page-down",           TD_CMD_PAGE_DOWN },
    { "page-up",             TD_CMD_PAGE_UP },
    { "next-value",          TD_CMD_NEXT_VALUE },
    { "prev-value",          TD_CMD_PREV_VALUE },
    { "next-null",           TD_CMD_NEXT_NULL },
    { "prev-null",           TD_CMD_PREV_NULL },
    { "move-col-left",       TD_CMD_MOVE_COL_LEFT },
    { "move-col-right",      TD_CMD_MOVE_COL_RIGHT },
    { "hide-col",            TD_CMD_HIDE_COL },
    { "toggle-key-col",      TD_CMD_TOGGLE_KEY_COL },
    { "autosize-col",        TD_CMD_AUTOSIZE_COL },
    { "autosize-all-cols",   TD_CMD_AUTOSIZE_ALL_COLS },
    { "set-col-width",       TD_CMD_SET_COL_WIDTH },
    { "unhide-all-cols",     TD_CMD_UNHIDE_ALL_COLS },
    { "rename-col",          TD_CMD_RENAME_COL },
    { "save",                TD_CMD_SAVE_SHEET },
    { "type-any",            TD_CMD_TYPE_ANY },
    { "type-str",            TD_CMD_TYPE_STR },
    { "type-int",            TD_CMD_TYPE_INT },
    { "type-float",          TD_CMD_TYPE_FLOAT },
    { "type-currency",       TD_CMD_TYPE_CURRENCY },
    { "type-date",           TD_CMD_TYPE_DATE },
    { "pop-sheet",           TD_CMD_POP_SHEET },
    { "quit",                TD_CMD_QUIT_ALL },
    { "select-row",          TD_CMD_SELECT_ROW },
    { "unselect-row",        TD_CMD_UNSELECT_ROW },
    { "toggle-row",          TD_CMD_TOGGLE_ROW },
    { "select-all",          TD_CMD_SELECT_ALL },
    { "unselect-all",        TD_CMD_UNSELECT_ALL },
    { "toggle-all",          TD_CMD_TOGGLE_ALL },
    { "select-regex",        TD_CMD_SELECT_REGEX },
    { "unselect-regex",      TD_CMD_UNSELECT_REGEX },
    { "select-all-regex",    TD_CMD_SELECT_ALL_REGEX },
    { "unselect-all-regex",  TD_CMD_UNSELECT_ALL_REGEX },
    { "find",                TD_CMD_SEARCH_FWD },
    { "search-bwd",          TD_CMD_SEARCH_BWD },
    { "search-all-fwd",      TD_CMD_SEARCH_ALL_FWD },
    { "search-all-bwd",      TD_CMD_SEARCH_ALL_BWD },
    { "search-next",         TD_CMD_SEARCH_NEXT },
    { "search-prev",         TD_CMD_SEARCH_PREV },
    { "dup-selected",        TD_CMD_DUP_SELECTED },
    { "delete-row",          TD_CMD_DELETE_ROW },
    { "delete-selected",     TD_CMD_DELETE_SELECTED },
    { "sort-asc",            TD_CMD_SORT_ASC },
    { "sort-desc",           TD_CMD_SORT_DESC },
    { "sort-keys-asc",       TD_CMD_SORT_KEYS_ASC },
    { "sort-keys-desc",      TD_CMD_SORT_KEYS_DESC },
    { "edit-cell",           TD_CMD_EDIT_CELL },
    { "edit-selected",       TD_CMD_EDIT_SELECTED },
    { "clear-cell",          TD_CMD_CLEAR_CELL },
    { "clear-selected",      TD_CMD_CLEAR_SELECTED },
    { "add-row",             TD_CMD_ADD_ROW },
    { "add-rows",            TD_CMD_ADD_ROWS },
    { "add-col",             TD_CMD_ADD_COL },
    { "dup-row",             TD_CMD_DUP_ROW },
    { "dup-col",             TD_CMD_DUP_COL },
    { "yank-row",            TD_CMD_YANK_ROW },
    { "yank-selected",       TD_CMD_YANK_SELECTED },
    { "yank-cell",           TD_CMD_YANK_CELL },
    { "yank-selected-cells", TD_CMD_YANK_SELECTED_CELLS },
    { "paste-after",         TD_CMD_PASTE_AFTER },
    { "paste-before",        TD_CMD_PASTE_BEFORE },
    { "paste-cell",          TD_CMD_PASTE_CELL },
    { "undo",                TD_CMD_UNDO },
    { "redo",                TD_CMD_REDO },
    { "show-cmdlog",         TD_CMD_SHOW_CMDLOG },
    { "freq-col",            TD_CMD_FREQ_COL },
    { "freq-keys",           TD_CMD_FREQ_KEYS },
    { "add-aggregator",      TD_CMD_AGGREGATOR },
    { "calc-aggregator",     TD_CMD_AGGREGATOR_ONE },
    { "describe-sheet",      TD_CMD_DESCRIBE },
    { "pivot-sheet",         TD_CMD_PIVOT },
    { "melt-sheet",          TD_CMD_MELT },
    { "join-sheets",         TD_CMD_JOIN },
    { "dive-row",            TD_CMD_DIVE_ROW },
    { "addcol-expr",         TD_CMD_ADD_COL_EXPR },
    { "setcol-expr",         TD_CMD_SET_COL_EXPR },
    { "split-col",           TD_CMD_SPLIT_COL_DELIM },
    { "capture-col",         TD_CMD_SPLIT_COL_REGEX },
    { "show-sheets",         TD_CMD_SHOW_SHEETS },
    { "show-all-sheets",     TD_CMD_SHOW_ALL_SHEETS },
    { "show-cols",           TD_CMD_SHOW_COLS },
    { "show-all-cols",       TD_CMD_SHOW_ALL_COLS },
    { "show-options",        TD_CMD_SHOW_OPTIONS },
    { "show-help-sheet",     TD_CMD_SHOW_HELP },
    { "plot-col",            TD_CMD_PLOT_COL },
    { "plot-all",            TD_CMD_PLOT_ALL },
};

td_cmd_t td_action_to_cmd(const char *id)
{
    if (!id || !id[0])
        return TD_CMD_NONE;
    for (size_t i = 0; i < COUNT(ACTION_MAP); i++) {
        if (strcmp(ACTION_MAP[i].id, id) == 0)
            return ACTION_MAP[i].cmd;
    }
    return TD_CMD_NONE;
}

tam_tui_actions_t *td_actions_new(bool user, char *err, size_t cap)
{
    tam_tui_actions_t *a = tam_tui_actions_new("tam-grid");

    if (err && cap > 0)
        err[0] = '\0';
    if (!a) {
        if (err && cap > 0)
            snprintf(err, cap, "out of memory");
        return NULL;
    }
    if (tam_tui_actions_add(a, TD_VIEW_SHEET, SHEET_ACTIONS,
                            COUNT(SHEET_ACTIONS)) < 0 ||
        tam_tui_actions_add(a, TD_VIEW_COMMA_Z, COMMA_Z_ACTIONS,
                            COUNT(COMMA_Z_ACTIONS)) < 0 ||
        tam_tui_actions_add(a, TD_VIEW_PLOT, PLOT_ACTIONS,
                            COUNT(PLOT_ACTIONS)) < 0) {
        if (err && cap > 0)
            snprintf(err, cap, "cannot register actions");
        tam_tui_actions_free(a);
        return NULL;
    }
    if (tam_tui_actions_load(a, user, NULL, err, cap) < 0) {
        char key[64];

        if (!tam_tui_actions_key(a, TD_VIEW_SHEET, "quit", key, sizeof(key))) {
            tam_tui_actions_free(a);
            return NULL;
        }
    }
    return a;
}

static int write_line(void *ctx, const char *line, size_t len)
{
    return fwrite(line, 1, len, (FILE *)ctx) == len ? 0 : -1;
}

int td_binds_print(const tam_tui_actions_t *actions, FILE *out)
{
    return tam_tui_actions_binds(actions, write_line, out);
}
