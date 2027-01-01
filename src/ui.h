#ifndef TD_UI_H
#define TD_UI_H

#include <stdbool.h>
#include <stddef.h>

#include <tam_tty.h>
#include <tam_tui.h>

#include "clipboard.h"
#include "cmdlog.h"
#include "csv.h"
#include "options.h"
#include "sheet.h"

enum {
    TD_ROLE_SELECTED = TAM_TUI_ROLE_PROGRAM,
    TD_ROLE_SELECTED_CURSOR,
    TD_ROLE_PLOT_0,
    TD_ROLE_PLOT_1,
    TD_ROLE_PLOT_2,
    TD_ROLE_PLOT_3,
    TD_ROLE_PLOT_4,
    TD_ROLE_PLOT_5,
    TD_ROLE_PLOT_6,
    TD_ROLE_PLOT_7
};

typedef enum {
    TD_PROMPT_NONE = 0,
    TD_PROMPT_RENAME_COL,
    TD_PROMPT_COL_WIDTH,
    TD_PROMPT_SAVE_SHEET,
    TD_PROMPT_SELECT_REGEX,
    TD_PROMPT_UNSELECT_REGEX,
    TD_PROMPT_SELECT_ALL_REGEX,
    TD_PROMPT_UNSELECT_ALL_REGEX,
    TD_PROMPT_SEARCH_FWD,
    TD_PROMPT_SEARCH_BWD,
    TD_PROMPT_SEARCH_ALL_FWD,
    TD_PROMPT_SEARCH_ALL_BWD,
    TD_PROMPT_EDIT_CELL,
    TD_PROMPT_EDIT_SELECTED,
    TD_PROMPT_ADD_ROWS,
    TD_PROMPT_AGGREGATOR,
    TD_PROMPT_AGGREGATOR_ONE,
    TD_PROMPT_JOIN,
    TD_PROMPT_ADD_COL_EXPR,
    TD_PROMPT_SET_COL_EXPR,
    TD_PROMPT_SPLIT_COL_DELIM,
    TD_PROMPT_SPLIT_COL_REGEX,
    TD_PROMPT_KIND_COUNT
} td_prompt_kind_t;

#define TD_PROMPT_HIST_MAX 64

typedef struct {
    char *items[TD_PROMPT_HIST_MAX];
    size_t len;
} td_prompt_hist_t;

typedef struct {
    size_t col;
    int x;
    int width;
} td_col_hit_t;

typedef struct {
    tam_tui_t *tui;
    tam_tty_t *tty;
    tam_tui_actions_t *actions;
    td_stack_t *stack;
    td_clipboard_t *clip;
    td_cmdlog_t *cmdlog;
    td_options_t *opts;
    const td_csv_opts_t *csv_opts;
    char msg[512];
    bool msg_err;
    bool running;
    bool confirm_quit_pending;
    bool comma_z;
    td_prompt_kind_t active_prompt;
    td_prompt_hist_t hist[TD_PROMPT_KIND_COUNT];
    td_col_hit_t col_hits[256];
    size_t ncol_hits;
    int header_row;
    int body_start_row;
    int body_rows;
    bool utf8;
} td_ui_t;

void td_ui_styles(tam_tui_t *tui);
void td_ui_init(td_ui_t *ui, tam_tui_t *tui, tam_tty_t *tty,
                tam_tui_actions_t *actions, td_stack_t *stack,
                td_clipboard_t *clip, td_cmdlog_t *cmdlog,
                td_options_t *opts, const td_csv_opts_t *csv_opts, bool utf8);
void td_ui_free(td_ui_t *ui);
int td_ui_draw(td_ui_t *ui);
void td_ui_event(td_ui_t *ui, const tam_tui_event_t *ev);
int td_ui_run(td_stack_t *stack, td_clipboard_t *clip, td_cmdlog_t *cmdlog,
              td_options_t *opts, const td_csv_opts_t *csv_opts);

#endif /* TD_UI_H */
