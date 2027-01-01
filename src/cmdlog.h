#ifndef TD_CMDLOG_H
#define TD_CMDLOG_H

#include <stdbool.h>
#include <stddef.h>

#include "arena.h"
#include "sheet.h"

typedef enum {
    TD_CMD_NONE = 0,
    TD_CMD_LEFT,
    TD_CMD_RIGHT,
    TD_CMD_UP,
    TD_CMD_DOWN,
    TD_CMD_FIRST_COL,
    TD_CMD_LAST_COL,
    TD_CMD_FIRST_ROW,
    TD_CMD_LAST_ROW,
    TD_CMD_PAGE_DOWN,
    TD_CMD_PAGE_UP,
    TD_CMD_NEXT_VALUE,
    TD_CMD_PREV_VALUE,
    TD_CMD_NEXT_NULL,
    TD_CMD_PREV_NULL,
    TD_CMD_MOVE_COL_LEFT,
    TD_CMD_MOVE_COL_RIGHT,
    TD_CMD_HIDE_COL,
    TD_CMD_TOGGLE_KEY_COL,
    TD_CMD_AUTOSIZE_COL,
    TD_CMD_AUTOSIZE_ALL_COLS,
    TD_CMD_SET_COL_WIDTH,
    TD_CMD_UNHIDE_ALL_COLS,
    TD_CMD_RENAME_COL,
    TD_CMD_SAVE_SHEET,
    TD_CMD_TYPE_ANY,
    TD_CMD_TYPE_STR,
    TD_CMD_TYPE_INT,
    TD_CMD_TYPE_FLOAT,
    TD_CMD_TYPE_CURRENCY,
    TD_CMD_TYPE_DATE,
    TD_CMD_POP_SHEET,
    TD_CMD_QUIT_ALL,
    TD_CMD_SELECT_ROW,
    TD_CMD_UNSELECT_ROW,
    TD_CMD_TOGGLE_ROW,
    TD_CMD_SELECT_ALL,
    TD_CMD_UNSELECT_ALL,
    TD_CMD_TOGGLE_ALL,
    TD_CMD_SELECT_REGEX,
    TD_CMD_UNSELECT_REGEX,
    TD_CMD_SELECT_ALL_REGEX,
    TD_CMD_UNSELECT_ALL_REGEX,
    TD_CMD_SEARCH_FWD,
    TD_CMD_SEARCH_BWD,
    TD_CMD_SEARCH_ALL_FWD,
    TD_CMD_SEARCH_ALL_BWD,
    TD_CMD_SEARCH_NEXT,
    TD_CMD_SEARCH_PREV,
    TD_CMD_DUP_SELECTED,
    TD_CMD_DELETE_ROW,
    TD_CMD_DELETE_SELECTED,
    TD_CMD_SORT_ASC,
    TD_CMD_SORT_DESC,
    TD_CMD_SORT_KEYS_ASC,
    TD_CMD_SORT_KEYS_DESC,
    TD_CMD_EDIT_CELL,
    TD_CMD_EDIT_SELECTED,
    TD_CMD_CLEAR_CELL,
    TD_CMD_CLEAR_SELECTED,
    TD_CMD_ADD_ROW,
    TD_CMD_ADD_ROWS,
    TD_CMD_ADD_COL,
    TD_CMD_DUP_ROW,
    TD_CMD_DUP_COL,
    TD_CMD_YANK_ROW,
    TD_CMD_YANK_SELECTED,
    TD_CMD_YANK_CELL,
    TD_CMD_YANK_SELECTED_CELLS,
    TD_CMD_PASTE_AFTER,
    TD_CMD_PASTE_BEFORE,
    TD_CMD_PASTE_CELL,
    TD_CMD_UNDO,
    TD_CMD_REDO,
    TD_CMD_SHOW_CMDLOG,
    TD_CMD_FREQ_COL,
    TD_CMD_FREQ_KEYS,
    TD_CMD_AGGREGATOR,
    TD_CMD_AGGREGATOR_ONE,
    TD_CMD_DESCRIBE,
    TD_CMD_PIVOT,
    TD_CMD_MELT,
    TD_CMD_JOIN,
    TD_CMD_DIVE_ROW,
    TD_CMD_ADD_COL_EXPR,
    TD_CMD_SET_COL_EXPR,
    TD_CMD_SPLIT_COL_DELIM,
    TD_CMD_SPLIT_COL_REGEX,
    TD_CMD_SHOW_SHEETS,
    TD_CMD_SHOW_ALL_SHEETS,
    TD_CMD_SHOW_COLS,
    TD_CMD_SHOW_ALL_COLS,
    TD_CMD_SHOW_OPTIONS,
    TD_CMD_SHOW_HELP,
    TD_CMD_COMMAND_PALETTE,
    TD_CMD_PLOT_COL,
    TD_CMD_PLOT_ALL,
    TD_CMD_REDRAW
} td_cmd_t;

typedef struct {
    td_cmd_t cmd;
    const char *longname;
    const char *keystrokes;
    bool takes_input;
    const char *description;
} td_cmd_meta_t;

typedef struct {
    const char *sheet;
    const char *col;
    const char *row;
    const char *longname;
    const char *input;
    const char *keystrokes;
    const char *comment;
} td_cmdlog_entry_t;

typedef struct {
    td_arena_t arena;
    td_cmdlog_entry_t *entries;
    size_t len;
    size_t cap;
} td_cmdlog_t;

typedef bool (*td_cmd_exec_fn)(td_cmd_t cmd, const char *input, void *ctx,
                               char *err, size_t err_cap);

const td_cmd_meta_t *td_cmd_meta(td_cmd_t cmd);
td_cmd_t td_cmd_from_longname(const char *longname);
size_t td_cmd_count(void);
const td_cmd_meta_t *td_cmd_at(size_t idx);

void td_cmdlog_init(td_cmdlog_t *log);
void td_cmdlog_free(td_cmdlog_t *log);
bool td_cmdlog_record(td_cmdlog_t *log, const td_sheet_t *s,
                      size_t cursor_row, size_t cursor_col, td_cmd_t cmd,
                      const char *input, const char *comment);
td_sheet_t *td_cmdlog_to_sheet(const td_cmdlog_t *log);

bool td_cmdlog_replay_sheet(const td_sheet_t *script, td_stack_t *stack,
                            td_cmd_exec_fn exec_fn, void *ctx,
                            const bool *quit_flag, char *err, size_t err_cap);
bool td_cmdlog_replay_file(const char *path, td_stack_t *stack,
                           td_cmd_exec_fn exec_fn, void *ctx,
                           const bool *quit_flag, char *err, size_t err_cap);

#endif /* TD_CMDLOG_H */
