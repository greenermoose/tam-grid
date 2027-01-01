#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include "ui.h"

#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "agg.h"
#include "binds.h"
#include "plot.h"
#include "tam-grid.h"
#include "utf8.h"
#include "version.h"

static volatile sig_atomic_t g_stop;
static volatile sig_atomic_t g_suspend;

static void on_stop(int sig)
{
    (void)sig;
    g_stop = 1;
}

static void on_tstp(int sig)
{
    (void)sig;
    g_suspend = 1;
}

static void install_signals(void)
{
    struct sigaction sa;

    memset(&sa, 0, sizeof(sa));
    sigemptyset(&sa.sa_mask);
    sa.sa_handler = on_stop;
    (void)sigaction(SIGINT, &sa, NULL);
    (void)sigaction(SIGTERM, &sa, NULL);
    (void)sigaction(SIGHUP, &sa, NULL);

    sa.sa_handler = on_tstp;
    (void)sigaction(SIGTSTP, &sa, NULL);
}

static bool locale_is_utf8(void)
{
    const char *s = getenv("LC_ALL");
    char buf[64];
    size_t n = 0;

    if (!s || !*s)
        s = getenv("LC_CTYPE");
    if (!s || !*s)
        s = getenv("LANG");
    if (!s)
        return false;
    while (*s && n + 1 < sizeof(buf))
        buf[n++] = (char)tolower((unsigned char)*s++);
    buf[n] = '\0';
    return strstr(buf, "utf-8") != NULL || strstr(buf, "utf8") != NULL;
}

static void ui_set_msg(td_ui_t *ui, bool err, const char *fmt, ...)
{
    va_list ap;

    if (!ui)
        return;
    ui->msg_err = err;
    va_start(ap, fmt);
    vsnprintf(ui->msg, sizeof(ui->msg), fmt, ap);
    va_end(ap);
}

static void ui_exec_ctx(td_ui_t *ui, td_exec_ctx_t *ctx)
{
    tam_tui_rect_t sc = tam_tui_screen(ui->tui);

    ctx->stack = ui->stack;
    ctx->clip = ui->clip;
    ctx->cmdlog = (ui->opts && ui->opts->record_cmdlog) ? ui->cmdlog : NULL;
    ctx->opts = ui->opts;
    ctx->csv_opts = ui->csv_opts;
    ctx->term_rows = sc.rows;
    ctx->msg = ui->msg;
    ctx->msg_cap = sizeof(ui->msg);
    ctx->msg_err = &ui->msg_err;
    ctx->quit = NULL;
}

void td_ui_styles(tam_tui_t *tui)
{
    static const int plot_256[TD_PLOT_MAX_SERIES] = { 2, 4, 3, 6, 5, 1, 7, 2 };

    if (!tui)
        return;

    /* Selected row and selected cursor cell */
    (void)tam_tui_style(tui, TAM_TUI_COLORS_256, TD_ROLE_SELECTED,
                        (tam_tui_style_t){ 15, 4, 0 });
    (void)tam_tui_style(tui, TAM_TUI_COLORS_256, TD_ROLE_SELECTED_CURSOR,
                        (tam_tui_style_t){ 15, 4, TAM_TUI_BOLD | TAM_TUI_REVERSE });
    (void)tam_tui_style(tui, TAM_TUI_COLORS_8, TD_ROLE_SELECTED,
                        (tam_tui_style_t){ 7, 4, 0 });
    (void)tam_tui_style(tui, TAM_TUI_COLORS_8, TD_ROLE_SELECTED_CURSOR,
                        (tam_tui_style_t){ 7, 4, TAM_TUI_BOLD | TAM_TUI_REVERSE });
    (void)tam_tui_style(tui, TAM_TUI_COLORS_NONE, TD_ROLE_SELECTED,
                        (tam_tui_style_t){ -1, -1, TAM_TUI_BOLD });
    (void)tam_tui_style(tui, TAM_TUI_COLORS_NONE, TD_ROLE_SELECTED_CURSOR,
                        (tam_tui_style_t){ -1, -1, TAM_TUI_BOLD | TAM_TUI_REVERSE });

    for (int i = 0; i < TD_PLOT_MAX_SERIES; i++) {
        (void)tam_tui_style(tui, TAM_TUI_COLORS_256, TD_ROLE_PLOT_0 + i,
                            (tam_tui_style_t){ plot_256[i], -1, 0 });
        (void)tam_tui_style(tui, TAM_TUI_COLORS_8, TD_ROLE_PLOT_0 + i,
                            (tam_tui_style_t){ plot_256[i], -1, 0 });
        (void)tam_tui_style(tui, TAM_TUI_COLORS_NONE, TD_ROLE_PLOT_0 + i,
                            (tam_tui_style_t){ -1, -1, 0 });
    }
}

void td_ui_init(td_ui_t *ui, tam_tui_t *tui, tam_tty_t *tty,
                tam_tui_actions_t *actions, td_stack_t *stack,
                td_clipboard_t *clip, td_cmdlog_t *cmdlog,
                td_options_t *opts, const td_csv_opts_t *csv_opts, bool utf8)
{
    memset(ui, 0, sizeof(*ui));
    ui->tui = tui;
    ui->tty = tty;
    ui->actions = actions;
    ui->stack = stack;
    ui->clip = clip;
    ui->cmdlog = cmdlog;
    ui->opts = opts;
    ui->csv_opts = csv_opts;
    ui->running = true;
    ui->utf8 = utf8;

    td_ui_styles(tui);
    tam_tui_guide_set(tui, "tam-grid");
    tam_tui_guide_context(tui, "Exploring tables",
        "Move with arrows or hjkl, edit with e, select with s, search with / or Ctrl+F. "
        "Two-key commands start with , or z. Press Ctrl+E for all commands.");
    tam_tui_use(tui, actions, TD_VIEW_SHEET);
}

void td_ui_free(td_ui_t *ui)
{
    if (!ui)
        return;
    for (size_t k = 0; k < TD_PROMPT_KIND_COUNT; k++) {
        for (size_t i = 0; i < ui->hist[k].len; i++)
            free(ui->hist[k].items[i]);
    }
    memset(ui, 0, sizeof(*ui));
}

static void hist_push(td_ui_t *ui, td_prompt_kind_t kind, const char *text)
{
    td_prompt_hist_t *h;
    char *copy;

    if (!ui || !text || !text[0] || (size_t)kind >= TD_PROMPT_KIND_COUNT)
        return;
    h = &ui->hist[kind];
    if (h->len > 0 && strcmp(h->items[h->len - 1], text) == 0)
        return;
    copy = strdup(text);
    if (!copy)
        return;
    if (h->len == TD_PROMPT_HIST_MAX) {
        free(h->items[0]);
        memmove(&h->items[0], &h->items[1],
                (TD_PROMPT_HIST_MAX - 1) * sizeof(h->items[0]));
        h->len--;
    }
    h->items[h->len++] = copy;
}

static void ui_put_clipped(tam_tui_t *t, tam_tui_rect_t area, int row, int col,
                           int width, const char *text, int role, bool utf8)
{
    size_t w;

    if (!text || width <= 0)
        return;
    w = td_utf8_width(text);
    if ((int)w <= width) {
        (void)tam_tui_put(t, area, row, col, text, TAM_TUI_NUL, role);
        return;
    }
    if (width == 1) {
        (void)tam_tui_put(t, area, row, col, utf8 ? "\xe2\x80\xa6" : "~",
                          TAM_TUI_NUL, role);
        return;
    }
    tam_tui_rect_t cell_area = { area.row + row, area.col + col, 1, width - 1 };
    (void)tam_tui_put(t, cell_area, 0, 0, text, TAM_TUI_NUL, role);
    (void)tam_tui_put(t, area, row, col + width - 1,
                      utf8 ? "\xe2\x80\xa6" : "~", TAM_TUI_NUL, role);
}

static void ui_draw_sep(tam_tui_t *t, tam_tui_rect_t body, int row, int col,
                        bool key, bool utf8)
{
    const char *glyph = utf8 ? (key ? "\xe2\x95\x91" : "\xe2\x94\x82") : "|";

    (void)tam_tui_put(t, body, row, col, glyph, TAM_TUI_NUL, TAM_TUI_ROLE_DIM);
}

static void ui_draw_footer(td_ui_t *ui, tam_tui_rect_t body, const td_sheet_t *s,
                           int start_row, int footer_rows)
{
    for (int f = 0; f < footer_rows; f++) {
        int y = start_row + f;
        int bx = 0;

        for (size_t pass = 0; pass < 2; pass++) {
            size_t start = pass == 0 ? 0 : s->left_col;

            for (size_t c = start; c < s->ncols && bx < body.cols; c++) {
                const td_col_t *col = &s->cols[c];
                int width;
                char text[512];
                int pad = 0;

                if (pass == 0 && !col->is_key)
                    continue;
                if (pass == 1 && col->is_key)
                    continue;
                width = td_sheet_col_width(s, c);
                if (width <= 0)
                    continue;

                if (f < (int)col->naggs) {
                    td_agg_kind_t ak = (td_agg_kind_t)col->aggs[f];
                    td_type_t rt = td_agg_result_type(ak, col->type);
                    td_val_t v = col->agg_vals[f];
                    char vbuf[256];

                    if (v.type == TD_TYPE_NULL)
                        snprintf(vbuf, sizeof(vbuf), "-");
                    else
                        (void)td_val_format(v, rt, vbuf, sizeof(vbuf));
                    snprintf(text, sizeof(text), "%s=%s",
                             td_agg_name(ak), vbuf);
                    if (td_type_is_numeric(rt) || ak == TD_AGG_COUNT ||
                        ak == TD_AGG_DISTINCT || ak == TD_AGG_NULLS) {
                        int tw = (int)td_utf8_width(text);

                        if (tw < width)
                            pad = width - tw;
                    }
                    ui_put_clipped(ui->tui, body, y, bx + pad, width - pad,
                                   text, TAM_TUI_ROLE_TITLE, ui->utf8);
                }
                bx += width;
                if (bx < body.cols) {
                    ui_draw_sep(ui->tui, body, y, bx, col->is_key, ui->utf8);
                    bx++;
                }
            }
        }
    }
}

static const char *active_view_name(const td_ui_t *ui)
{
    const td_sheet_t *s = td_stack_active(ui->stack);

    if (ui->comma_z)
        return TD_VIEW_COMMA_Z;
    if (s && s->kind == TD_SHEET_PLOT)
        return TD_VIEW_PLOT;
    return TD_VIEW_SHEET;
}

int td_ui_draw(td_ui_t *ui)
{
    td_sheet_t *s;
    char title_loc[256] = "";
    char state[512] = "";

    if (!ui || !ui->tui)
        return -1;

    s = td_stack_active(ui->stack);
    tam_tui_use(ui->tui, ui->actions, active_view_name(ui));
    tam_tui_frame_begin(ui->tui);

    if (!tam_tui_too_small(ui->tui)) {
        tam_tui_rect_t screen = tam_tui_screen(ui->tui);
        tam_tui_rect_t body = tam_tui_body(ui->tui);

        if (s) {
            if (s->ncols == 0) {
                snprintf(title_loc, sizeof(title_loc),
                         "[%zu/%zu] %s  r%zu c0  %zu rows (%zu selected)",
                         ui->stack->len, ui->stack->len,
                         s->name ? s->name : "",
                         s->nrows ? s->cursor_row + 1 : (size_t)0,
                         s->nrows, s->nselected);
            } else {
                size_t col_idx = s->cursor_col < s->ncols ? s->cursor_col : 0;
                size_t r1 = s->nrows ? s->cursor_row + 1 : 0;
                const char *cname = s->cols[col_idx].name
                                        ? s->cols[col_idx].name
                                        : "";

                snprintf(title_loc, sizeof(title_loc),
                         "[%zu/%zu] %s  r%zu c%zu:%s  %zu rows (%zu selected)",
                         ui->stack->len, ui->stack->len,
                         s->name ? s->name : "", r1, col_idx + 1, cname,
                         s->nrows, s->nselected);
            }
        } else {
            snprintf(title_loc, sizeof(title_loc), "empty");
        }
        (void)tam_tui_title(ui->tui, "tam-grid", title_loc);

        ui->ncol_hits = 0;
        ui->header_row = body.row;
        ui->body_start_row = body.row + 1;
        ui->body_rows = 0;

        if (s && body.rows >= 1 && body.cols >= 1) {
            if (s->kind == TD_SHEET_PLOT) {
                td_plot_render(ui->tui, body, s,
                               ui->opts ? ui->opts->braille_plot : true,
                               ui->utf8);
            } else {
                int footer_rows = td_sheet_footer_rows(s, screen.rows);
                int grid_rows = body.rows - 1 - footer_rows;
                int x = 0;

                if (grid_rows < 0)
                    grid_rows = 0;
                td_sheet_ensure_cursor_visible(s, grid_rows > 0 ? grid_rows : 1,
                                               body.cols);
                ui->body_rows = grid_rows;

                /* Header row */
                for (size_t pass = 0; pass < 2; pass++) {
                    size_t start = pass == 0 ? 0 : s->left_col;

                    for (size_t c = start; c < s->ncols && x < body.cols; c++) {
                        td_col_t *col = &s->cols[c];
                        int width;
                        char header[256];
                        int role;

                        if (pass == 0 && !col->is_key)
                            continue;
                        if (pass == 1 && col->is_key)
                            continue;
                        width = td_sheet_col_width(s, c);
                        if (width <= 0)
                            continue;

                        if (ui->ncol_hits < sizeof(ui->col_hits) / sizeof(ui->col_hits[0])) {
                            ui->col_hits[ui->ncol_hits++] = (td_col_hit_t){
                                .col = c, .x = body.col + x, .width = width
                            };
                        }

                        role = (c == s->cursor_col) ? TAM_TUI_ROLE_CURRENT
                                                    : TAM_TUI_ROLE_TITLE;
                        if (c == s->cursor_col) {
                            tam_tui_rect_t ha = { body.row, body.col + x, 1, width };
                            tam_tui_fill(ui->tui, ha, role);
                        }
                        td_sheet_header(header, sizeof(header), col);
                        ui_put_clipped(ui->tui, body, 0, x, width, header,
                                       role, ui->utf8);
                        x += width;
                        if (x < body.cols) {
                            ui_draw_sep(ui->tui, body, 0, x, col->is_key,
                                        ui->utf8);
                            x++;
                        }
                    }
                }
                while (x < body.cols) {
                    (void)tam_tui_put(ui->tui, body, 0, x,
                                      ui->utf8 ? "\xe2\x94\x80" : "-",
                                      TAM_TUI_NUL, TAM_TUI_ROLE_DIM);
                    x++;
                }

                /* Data rows */
                for (int i = 0; i < grid_rows; i++) {
                    size_t vr = s->top_row + (size_t)i;
                    size_t physical;
                    int bx = 0;
                    bool selected;

                    if (vr >= s->nrows)
                        break;
                    physical = s->row_order[vr];
                    selected = td_sheet_is_selected(s, physical);

                    for (size_t pass = 0; pass < 2; pass++) {
                        size_t start = pass == 0 ? 0 : s->left_col;

                        for (size_t c = start; c < s->ncols && bx < body.cols; c++) {
                            td_col_t *col = &s->cols[c];
                            int width;
                            char value[512];
                            int role = TAM_TUI_ROLE_TEXT;
                            bool is_cur = (vr == s->cursor_row &&
                                           c == s->cursor_col);
                            bool is_num_col = col->type == TD_TYPE_INT ||
                                              col->type == TD_TYPE_FLOAT ||
                                              col->type == TD_TYPE_CURRENCY;
                            int pad = 0;

                            if (pass == 0 && !col->is_key)
                                continue;
                            if (pass == 1 && col->is_key)
                                continue;
                            width = td_sheet_col_width(s, c);
                            if (width <= 0)
                                continue;

                            td_val_t cell = col->cells[physical];
                            if (cell.type == TD_TYPE_ANY &&
                                col->type != TD_TYPE_ANY) {
                                cell = td_val_parse(td_val_as_slice(cell),
                                                    col->type);
                            }
                            td_val_format(cell, col->type, value, sizeof(value));

                            if (selected && is_cur)
                                role = TD_ROLE_SELECTED_CURSOR;
                            else if (selected)
                                role = TD_ROLE_SELECTED;
                            else if (is_cur)
                                role = TAM_TUI_ROLE_CURRENT;
                            else if (cell.type == TD_TYPE_ERR)
                                role = TAM_TUI_ROLE_ERROR;
                            else if (vr == s->cursor_row)
                                role = TAM_TUI_ROLE_TITLE;

                            if (selected || is_cur) {
                                tam_tui_rect_t ca = {
                                    body.row + 1 + i, body.col + bx, 1, width
                                };
                                tam_tui_fill(ui->tui, ca, role);
                            }
                            if (is_num_col && cell.type != TD_TYPE_ERR) {
                                int vw = (int)td_utf8_width(value);

                                if (vw < width)
                                    pad = width - vw;
                            }
                            ui_put_clipped(ui->tui, body, 1 + i, bx + pad,
                                           width - pad, value, role, ui->utf8);
                            bx += width;
                            if (bx < body.cols) {
                                ui_draw_sep(ui->tui, body, 1 + i, bx,
                                            col->is_key, ui->utf8);
                                bx++;
                            }
                        }
                    }
                }

                if (footer_rows > 0)
                    ui_draw_footer(ui, body, s, 1 + grid_rows, footer_rows);
            }
        }

        if (ui->msg[0]) {
            snprintf(state, sizeof(state), "%s", ui->msg);
        } else if (ui->comma_z) {
            snprintf(state, sizeof(state), "PREFIX ,z (d:clear-sel  y:yank-sel)");
        } else if (s && s->ncols > 0 && s->cursor_col < s->ncols) {
            snprintf(state, sizeof(state), "%s | r%zu c%zu:%s",
                     s->name ? s->name : "",
                     s->nrows ? s->cursor_row + 1 : (size_t)0,
                     s->cursor_col + 1,
                     s->cols[s->cursor_col].name ? s->cols[s->cursor_col].name : "");
        } else if (s) {
            snprintf(state, sizeof(state), "%s | %zu rows",
                     s->name ? s->name : "", s->nrows);
        }

        tam_tui_status(ui->tui, &(tam_tui_status_t){
            .left = state,
            .left_role = ui->msg_err ? TAM_TUI_ROLE_ERROR : TAM_TUI_ROLE_STATUS,
            .hints = tam_tui_hints(ui->tui),
            .name = "tam-grid",
            .version = TD_VERSION_STRING,
        });
    }

    return tam_tui_frame_end(ui->tui);
}

static void start_prompt(td_ui_t *ui, td_prompt_kind_t kind,
                         const char *label, const char *initial)
{
    td_prompt_hist_t *h = &ui->hist[kind];
    tam_tui_prompt_options_t po = {
        .label = label,
        .initial = initial,
        .history = h->len > 0 ? (const char *const *)h->items : NULL,
        .nhistory = h->len,
    };

    if (tam_tui_prompt(ui->tui, &po) == 0)
        ui->active_prompt = kind;
    else
        ui_set_msg(ui, true, "cannot open prompt");
}

static void start_edit_cell_prompt(td_ui_t *ui, const td_sheet_t *s)
{
    char stack_buf[512];
    td_val_t v;
    td_type_t type;
    size_t n;

    if (!s || s->nrows == 0 || s->ncols == 0 ||
        s->cursor_row >= s->nrows || s->cursor_col >= s->ncols)
        return;

    v = td_sheet_get_cell(s, s->row_order[s->cursor_row], s->cursor_col);
    type = s->cols[s->cursor_col].type;
    n = td_val_format(v, type, stack_buf, sizeof(stack_buf));
    if (n < sizeof(stack_buf)) {
        start_prompt(ui, TD_PROMPT_EDIT_CELL, "edit cell:", stack_buf);
        return;
    }
    char *dyn = malloc(n + 1);

    if (!dyn) {
        start_prompt(ui, TD_PROMPT_EDIT_CELL, "edit cell:", "");
        return;
    }
    (void)td_val_format(v, type, dyn, n + 1);
    start_prompt(ui, TD_PROMPT_EDIT_CELL, "edit cell:", dyn);
    free(dyn);
}

static td_cmd_t prompt_to_cmd(td_prompt_kind_t kind)
{
    switch (kind) {
    case TD_PROMPT_RENAME_COL:         return TD_CMD_RENAME_COL;
    case TD_PROMPT_COL_WIDTH:          return TD_CMD_SET_COL_WIDTH;
    case TD_PROMPT_SAVE_SHEET:         return TD_CMD_SAVE_SHEET;
    case TD_PROMPT_SELECT_REGEX:       return TD_CMD_SELECT_REGEX;
    case TD_PROMPT_UNSELECT_REGEX:     return TD_CMD_UNSELECT_REGEX;
    case TD_PROMPT_SELECT_ALL_REGEX:   return TD_CMD_SELECT_ALL_REGEX;
    case TD_PROMPT_UNSELECT_ALL_REGEX: return TD_CMD_UNSELECT_ALL_REGEX;
    case TD_PROMPT_SEARCH_FWD:         return TD_CMD_SEARCH_FWD;
    case TD_PROMPT_SEARCH_BWD:         return TD_CMD_SEARCH_BWD;
    case TD_PROMPT_SEARCH_ALL_FWD:     return TD_CMD_SEARCH_ALL_FWD;
    case TD_PROMPT_SEARCH_ALL_BWD:     return TD_CMD_SEARCH_ALL_BWD;
    case TD_PROMPT_EDIT_CELL:          return TD_CMD_EDIT_CELL;
    case TD_PROMPT_EDIT_SELECTED:      return TD_CMD_EDIT_SELECTED;
    case TD_PROMPT_ADD_ROWS:           return TD_CMD_ADD_ROWS;
    case TD_PROMPT_AGGREGATOR:         return TD_CMD_AGGREGATOR;
    case TD_PROMPT_AGGREGATOR_ONE:     return TD_CMD_AGGREGATOR_ONE;
    case TD_PROMPT_JOIN:               return TD_CMD_JOIN;
    case TD_PROMPT_ADD_COL_EXPR:       return TD_CMD_ADD_COL_EXPR;
    case TD_PROMPT_SET_COL_EXPR:       return TD_CMD_SET_COL_EXPR;
    case TD_PROMPT_SPLIT_COL_DELIM:    return TD_CMD_SPLIT_COL_DELIM;
    case TD_PROMPT_SPLIT_COL_REGEX:    return TD_CMD_SPLIT_COL_REGEX;
    default:                           return TD_CMD_NONE;
    }
}

static const char *prompt_cancel_msg(td_prompt_kind_t kind)
{
    switch (kind) {
    case TD_PROMPT_RENAME_COL:         return "rename cancelled";
    case TD_PROMPT_COL_WIDTH:          return "width cancelled";
    case TD_PROMPT_SAVE_SHEET:         return "save cancelled";
    case TD_PROMPT_SEARCH_FWD:
    case TD_PROMPT_SEARCH_BWD:
    case TD_PROMPT_SEARCH_ALL_FWD:
    case TD_PROMPT_SEARCH_ALL_BWD:     return "search cancelled";
    case TD_PROMPT_SELECT_REGEX:
    case TD_PROMPT_UNSELECT_REGEX:
    case TD_PROMPT_SELECT_ALL_REGEX:
    case TD_PROMPT_UNSELECT_ALL_REGEX: return "selection cancelled";
    case TD_PROMPT_EDIT_CELL:
    case TD_PROMPT_EDIT_SELECTED:      return "edit cancelled";
    case TD_PROMPT_ADD_ROWS:           return "add rows cancelled";
    case TD_PROMPT_AGGREGATOR:
    case TD_PROMPT_AGGREGATOR_ONE:     return "aggregator cancelled";
    case TD_PROMPT_JOIN:               return "join cancelled";
    case TD_PROMPT_ADD_COL_EXPR:
    case TD_PROMPT_SET_COL_EXPR:       return "expr cancelled";
    case TD_PROMPT_SPLIT_COL_DELIM:
    case TD_PROMPT_SPLIT_COL_REGEX:    return "split cancelled";
    default:                           return "cancelled";
    }
}

static void run_sheet_command(td_ui_t *ui, td_cmd_t cmd)
{
    td_sheet_t *s = td_stack_active(ui->stack);
    td_exec_ctx_t ctx;

    if (!s)
        return;

    switch (cmd) {
    case TD_CMD_NONE:
        return;
    case TD_CMD_SET_COL_WIDTH: {
        char wbuf[32];

        if (s->ncols == 0 || s->cursor_col >= s->ncols)
            return;
        snprintf(wbuf, sizeof(wbuf), "%d",
                 td_sheet_col_width(s, s->cursor_col));
        start_prompt(ui, TD_PROMPT_COL_WIDTH, "column width:", wbuf);
        return;
    }
    case TD_CMD_RENAME_COL:
        if (s->ncols == 0 || s->cursor_col >= s->ncols)
            return;
        start_prompt(ui, TD_PROMPT_RENAME_COL, "rename column:",
                     s->cols[s->cursor_col].name);
        return;
    case TD_CMD_SAVE_SHEET: {
        const char *def = (s->source_path && s->source_path[0] &&
                           strcmp(s->source_path, "(built-in)") != 0)
                              ? s->source_path
                              : "output.csv";

        start_prompt(ui, TD_PROMPT_SAVE_SHEET, "save to:", def);
        return;
    }
    case TD_CMD_SELECT_REGEX:
        start_prompt(ui, TD_PROMPT_SELECT_REGEX, "select regex:", "");
        return;
    case TD_CMD_UNSELECT_REGEX:
        start_prompt(ui, TD_PROMPT_UNSELECT_REGEX, "unselect regex:", "");
        return;
    case TD_CMD_SELECT_ALL_REGEX:
        start_prompt(ui, TD_PROMPT_SELECT_ALL_REGEX, "select all regex:", "");
        return;
    case TD_CMD_UNSELECT_ALL_REGEX:
        start_prompt(ui, TD_PROMPT_UNSELECT_ALL_REGEX,
                     "unselect all regex:", "");
        return;
    case TD_CMD_SEARCH_FWD:
        start_prompt(ui, TD_PROMPT_SEARCH_FWD, "find:", "");
        return;
    case TD_CMD_SEARCH_BWD:
        start_prompt(ui, TD_PROMPT_SEARCH_BWD, "find back:", "");
        return;
    case TD_CMD_SEARCH_ALL_FWD:
        start_prompt(ui, TD_PROMPT_SEARCH_ALL_FWD, "find all:", "");
        return;
    case TD_CMD_SEARCH_ALL_BWD:
        start_prompt(ui, TD_PROMPT_SEARCH_ALL_BWD, "find all back:", "");
        return;
    case TD_CMD_EDIT_CELL:
        if (s->nrows == 0 || s->ncols == 0 ||
            s->cursor_row >= s->nrows || s->cursor_col >= s->ncols) {
            ui_set_msg(ui, true, "no cell to edit");
            return;
        }
        start_edit_cell_prompt(ui, s);
        return;
    case TD_CMD_EDIT_SELECTED:
        if (s->nselected == 0) {
            ui_set_msg(ui, true, "no rows selected");
            return;
        }
        if (s->ncols == 0 || s->cursor_col >= s->ncols)
            return;
        start_prompt(ui, TD_PROMPT_EDIT_SELECTED, "set selected to:", "");
        return;
    case TD_CMD_ADD_ROWS:
        start_prompt(ui, TD_PROMPT_ADD_ROWS, "add rows:", "1");
        return;
    case TD_CMD_AGGREGATOR:
        if (s->ncols == 0 || s->cursor_col >= s->ncols) {
            ui_set_msg(ui, true, "no column");
            return;
        }
        start_prompt(ui, TD_PROMPT_AGGREGATOR, "add aggregator:", "");
        return;
    case TD_CMD_AGGREGATOR_ONE:
        if (s->ncols == 0 || s->cursor_col >= s->ncols) {
            ui_set_msg(ui, true, "no column");
            return;
        }
        start_prompt(ui, TD_PROMPT_AGGREGATOR_ONE, "calc aggregator:", "");
        return;
    case TD_CMD_JOIN:
        if (ui->stack->len < 2) {
            ui_set_msg(ui, true, "need at least 2 sheets on stack to join");
            return;
        }
        start_prompt(ui, TD_PROMPT_JOIN,
                     "join (inner/outer/full/diff/append/extend):", "inner");
        return;
    case TD_CMD_ADD_COL_EXPR:
        start_prompt(ui, TD_PROMPT_ADD_COL_EXPR, "add column expr:", "");
        return;
    case TD_CMD_SET_COL_EXPR:
        if (s->nselected == 0) {
            ui_set_msg(ui, true, "no rows selected");
            return;
        }
        if (s->ncols == 0 || s->cursor_col >= s->ncols) {
            ui_set_msg(ui, true, "no column");
            return;
        }
        start_prompt(ui, TD_PROMPT_SET_COL_EXPR, "set selected expr:", "");
        return;
    case TD_CMD_SPLIT_COL_DELIM:
        if (s->ncols == 0 || s->cursor_col >= s->ncols) {
            ui_set_msg(ui, true, "no column");
            return;
        }
        start_prompt(ui, TD_PROMPT_SPLIT_COL_DELIM, "split delimiter:", "");
        return;
    case TD_CMD_SPLIT_COL_REGEX:
        if (s->ncols == 0 || s->cursor_col >= s->ncols) {
            ui_set_msg(ui, true, "no column");
            return;
        }
        start_prompt(ui, TD_PROMPT_SPLIT_COL_REGEX, "capture regex:", "");
        return;
    default:
        break;
    }

    ui_exec_ctx(ui, &ctx);
    ctx.quit = &ui->running;
    bool quit_req = false;
    ctx.quit = &quit_req;
    (void)td_exec_action(cmd, NULL, &ctx, NULL, 0);
    if (quit_req)
        ui->running = false;
}

static bool hit_col_at(const td_ui_t *ui, int col0, size_t *out_col)
{
    for (size_t i = 0; i < ui->ncol_hits; i++) {
        if (col0 >= ui->col_hits[i].x &&
            col0 < ui->col_hits[i].x + ui->col_hits[i].width) {
            *out_col = ui->col_hits[i].col;
            return true;
        }
    }
    return false;
}

static void handle_mouse(td_ui_t *ui, const tam_key_event_t *m)
{
    td_sheet_t *s = td_stack_active(ui->stack);
    int row0 = m->row - 1;
    int col0 = m->col - 1;

    if (!s || m->release || m->motion)
        return;

    ui->msg[0] = '\0';
    ui->msg_err = false;

    if (s->kind == TD_SHEET_PLOT) {
        if (m->button == TAM_MOUSE_WHEEL_UP)
            td_plot_pan_zoom(s, 0, 0, 0.8, false);
        else if (m->button == TAM_MOUSE_WHEEL_DOWN)
            td_plot_pan_zoom(s, 0, 0, 1.25, false);
        else if (m->button == TAM_MOUSE_RIGHT) {
            tam_tui_menu_title(ui->tui, "Plot");
            (void)tam_tui_menu(ui->tui, true);
        }
        return;
    }

    if (m->button == TAM_MOUSE_WHEEL_UP) {
        size_t step = 3;
        s->cursor_row = (s->cursor_row > step) ? (s->cursor_row - step) : 0;
        return;
    }
    if (m->button == TAM_MOUSE_WHEEL_DOWN) {
        if (s->nrows > 0) {
            s->cursor_row += 3;
            if (s->cursor_row >= s->nrows)
                s->cursor_row = s->nrows - 1;
        }
        return;
    }

    if (m->button != TAM_MOUSE_LEFT && m->button != TAM_MOUSE_RIGHT)
        return;

    size_t clicked_col = 0;
    bool on_col = hit_col_at(ui, col0, &clicked_col);

    /* Click on column header */
    if (row0 == ui->header_row && on_col) {
        if (m->button == TAM_MOUSE_LEFT) {
            if (s->cursor_col == clicked_col) {
                run_sheet_command(ui, TD_CMD_SORT_ASC);
            } else {
                s->cursor_col = clicked_col;
            }
        } else {
            s->cursor_col = clicked_col;
            tam_tui_menu_title(ui->tui,
                s->cols[clicked_col].name ? s->cols[clicked_col].name : "Column");
            (void)tam_tui_menu(ui->tui, false);
        }
        return;
    }

    /* Click on body row */
    if (row0 >= ui->body_start_row &&
        row0 < ui->body_start_row + ui->body_rows) {
        size_t vr = s->top_row + (size_t)(row0 - ui->body_start_row);
        if (vr < s->nrows) {
            bool same = (s->cursor_row == vr) &&
                        (!on_col || s->cursor_col == clicked_col);
            s->cursor_row = vr;
            if (on_col)
                s->cursor_col = clicked_col;
            if (m->button == TAM_MOUSE_RIGHT) {
                const char *title = (on_col && s->cols[clicked_col].name)
                                        ? s->cols[clicked_col].name
                                        : (s->name ? s->name : "Cell");
                tam_tui_menu_title(ui->tui, title);
                (void)tam_tui_menu(ui->tui, false);
            } else if (same) {
                run_sheet_command(ui, TD_CMD_DIVE_ROW);
            }
        }
    }
}

static void handle_action(td_ui_t *ui, const char *id)
{
    td_sheet_t *s = td_stack_active(ui->stack);

    if (!id)
        return;
    if (ui->comma_z) {
        ui->comma_z = false;
        if (strcmp(id, "cancel") == 0) {
            ui_set_msg(ui, false, "cancelled");
            return;
        }
    }

    if (strcmp(id, "guidance") == 0) {
        (void)tam_tui_help(ui->tui);
        return;
    }
    if (strcmp(id, "execute") == 0) {
        tam_tui_menu_title(ui->tui, "tam-grid commands");
        (void)tam_tui_menu(ui->tui, true);
        return;
    }
    if (strcmp(id, "clear-screen") == 0) {
        tam_tui_invalidate(ui->tui);
        return;
    }
    if (strcmp(id, "pause") == 0) {
        if (ui->tty) {
            (void)tam_tui_suspend(ui->tui);
            (void)tam_tty_job_stop(ui->tty);
            (void)tam_tui_resume(ui->tui);
        }
        return;
    }
    if (strcmp(id, "reload-keys") == 0) {
        char err[160] = "";

        if (tam_tui_actions_reload(ui->actions, err, sizeof(err)) < 0)
            ui_set_msg(ui, true, "%s", err[0] ? err : "key reload failed");
        else
            ui_set_msg(ui, false, "reloaded keys");
        return;
    }
    if (strcmp(id, "prefix-comma-z") == 0) {
        ui->comma_z = true;
        return;
    }
    if (strcmp(id, "cancel") == 0)
        return;

    if (strcmp(id, "quit") == 0) {
        if (ui->opts && ui->opts->confirm_quit) {
            if (tam_tui_confirm(ui->tui, "Quit tam-grid?", false) == 0)
                ui->confirm_quit_pending = true;
        } else {
            ui->running = false;
        }
        return;
    }
    if (strcmp(id, "pop-sheet") == 0) {
        if (ui->stack->len <= 1 && ui->opts && ui->opts->confirm_quit) {
            if (tam_tui_confirm(ui->tui, "Quit tam-grid?", false) == 0)
                ui->confirm_quit_pending = true;
            return;
        }
        run_sheet_command(ui, TD_CMD_POP_SHEET);
        return;
    }

    if (s && s->kind == TD_SHEET_PLOT) {
        if (strcmp(id, "plot-pan-left") == 0) {
            td_plot_pan_zoom(s, -1, 0, 1.0, false);
            return;
        }
        if (strcmp(id, "plot-pan-right") == 0) {
            td_plot_pan_zoom(s, 1, 0, 1.0, false);
            return;
        }
        if (strcmp(id, "plot-pan-up") == 0) {
            td_plot_pan_zoom(s, 0, 1, 1.0, false);
            return;
        }
        if (strcmp(id, "plot-pan-down") == 0) {
            td_plot_pan_zoom(s, 0, -1, 1.0, false);
            return;
        }
        if (strcmp(id, "plot-zoom-in") == 0) {
            td_plot_pan_zoom(s, 0, 0, 0.8, false);
            return;
        }
        if (strcmp(id, "plot-zoom-out") == 0) {
            td_plot_pan_zoom(s, 0, 0, 1.25, false);
            return;
        }
        if (strcmp(id, "plot-reset") == 0) {
            td_plot_pan_zoom(s, 0, 0, 1.0, true);
            return;
        }
    }

    td_cmd_t cmd = td_action_to_cmd(id);
    if (cmd != TD_CMD_NONE)
        run_sheet_command(ui, cmd);
}

void td_ui_event(td_ui_t *ui, const tam_tui_event_t *ev)
{
    if (!ui || !ev)
        return;

    switch (ev->type) {
    case TAM_TUI_EVENT_ACTION:
        ui->msg[0] = '\0';
        ui->msg_err = false;
        handle_action(ui, ev->action);
        break;
    case TAM_TUI_EVENT_TEXT:
        if (ui->comma_z) {
            ui->comma_z = false;
            ui_set_msg(ui, false, "unknown ,z command");
        }
        break;
    case TAM_TUI_EVENT_MOUSE:
        handle_mouse(ui, &ev->key);
        break;
    case TAM_TUI_EVENT_SUBMIT:
        if (ui->active_prompt != TD_PROMPT_NONE) {
            td_prompt_kind_t kind = ui->active_prompt;
            td_cmd_t cmd = prompt_to_cmd(kind);
            td_exec_ctx_t ctx;
            bool quit_req = false;

            ui->active_prompt = TD_PROMPT_NONE;
            ui->msg[0] = '\0';
            ui->msg_err = false;
            hist_push(ui, kind, ev->text);
            if (cmd != TD_CMD_NONE) {
                ui_exec_ctx(ui, &ctx);
                ctx.quit = &quit_req;
                (void)td_exec_action(cmd, ev->text, &ctx, NULL, 0);
                if (quit_req)
                    ui->running = false;
            }
        }
        break;
    case TAM_TUI_EVENT_ANSWER:
        if (ui->confirm_quit_pending) {
            ui->confirm_quit_pending = false;
            if (ev->yes)
                ui->running = false;
            else
                ui_set_msg(ui, false, "quit cancelled");
        }
        break;
    case TAM_TUI_EVENT_CANCEL:
        if (ui->active_prompt != TD_PROMPT_NONE) {
            td_prompt_kind_t kind = ui->active_prompt;
            ui->active_prompt = TD_PROMPT_NONE;
            ui_set_msg(ui, false, "%s", prompt_cancel_msg(kind));
        } else if (ui->confirm_quit_pending) {
            ui->confirm_quit_pending = false;
            ui_set_msg(ui, false, "quit cancelled");
        }
        break;
    case TAM_TUI_EVENT_REDRAW:
    default:
        break;
    }

    if (ui->running && ui->tui && ui->actions)
        tam_tui_use(ui->tui, ui->actions, active_view_name(ui));
}

int td_ui_run(td_stack_t *stack, td_clipboard_t *clip, td_cmdlog_t *cmdlog,
              td_options_t *opts, const td_csv_opts_t *csv_opts)
{
    tam_tty_t tty;
    const char *term = getenv("TERM");
    bool console = term != NULL && strcmp(term, "linux") == 0;
    bool dumb = term != NULL && strcmp(term, "dumb") == 0;
    bool utf8 = !dumb && locale_is_utf8();

    if (tam_tty_open(&tty, STDIN_FILENO, STDOUT_FILENO) != 0) {
        fprintf(stderr, "tam-grid: cannot open controlling terminal\n");
        return 1;
    }
    (void)tam_tty_watch_resize(&tty);

    tam_tui_colors_t colors = TAM_TUI_COLORS_AUTO;
    if (getenv("NO_COLOR") != NULL || dumb)
        colors = TAM_TUI_COLORS_NONE;
    else if (console)
        colors = TAM_TUI_COLORS_8;

    tam_tui_chars_t chars = dumb ? TAM_TUI_CHARS_ASCII : TAM_TUI_CHARS_AUTO;
    const tam_tui_options_t topt = {
        .tty = &tty,
        .colors = colors,
        .chars = chars,
        .editor_input = true,
    };
    tam_tui_t *tui = tam_tui_open(&topt);
    if (!tui) {
        tam_tty_close(&tty);
        fprintf(stderr, "tam-grid: cannot open terminal interface\n");
        return 1;
    }

    char key_err[160] = "";
    tam_tui_actions_t *actions = td_actions_new(true, key_err, sizeof(key_err));
    if (!actions) {
        tam_tui_close(tui);
        fprintf(stderr, "tam-grid: %s\n",
                key_err[0] ? key_err : "cannot initialize actions");
        return 1;
    }

    td_ui_t ui;
    td_ui_init(&ui, tui, &tty, actions, stack, clip, cmdlog, opts, csv_opts,
               utf8);
    if (key_err[0])
        ui_set_msg(&ui, true, "%s", key_err);

    int keys_fd = tam_tui_keys_watch(actions);
    if (keys_fd >= 0)
        tam_tty_watch_fd(&tty, keys_fd);

    install_signals();

    while (ui.running && !g_stop) {
        if (g_suspend) {
            g_suspend = 0;
            (void)tam_tui_suspend(tui);
            (void)tam_tty_job_stop(&tty);
            (void)tam_tui_resume(tui);
        }

        if (td_ui_draw(&ui) < 0)
            break;

        uint8_t inbuf[64];
        int timeout = tam_tui_waiting(tui) ? 50 : -1;
        int n = tam_tty_read(&tty, inbuf, sizeof(inbuf), timeout);

        if (n == TAM_TTY_RESIZED) {
            (void)tam_tui_resize(tui, tty.rows, tty.cols);
            continue;
        }
        if (n == TAM_TTY_WOKEN) {
            if (keys_fd >= 0 && tam_tui_keys_signaled(actions, keys_fd)) {
                char kerr[160] = "";
                if (tam_tui_actions_reload(actions, kerr, sizeof(kerr)) < 0)
                    ui_set_msg(&ui, true, "%s",
                               kerr[0] ? kerr : "key reload failed");
                else
                    ui_set_msg(&ui, false, "reloaded keys");
            }
            continue;
        }
        if (n == TAM_TTY_EOF || n < 0) {
            if (n < 0 && errno == EINTR)
                continue;
            break;
        }
        if (n == 0) {
            tam_tui_event_t ev;
            while (tam_tui_waiting(tui) && tam_tui_timeout(tui, &ev) == 1) {
                td_ui_event(&ui, &ev);
                if (!ui.running)
                    break;
            }
            continue;
        }

        size_t off = 0;
        while (off < (size_t)n && ui.running) {
            int took = tam_tui_feed(tui, inbuf + off, (size_t)n - off);
            if (took < 0)
                break;
            off += (size_t)took;
            tam_tui_event_t ev;
            while (tam_tui_next(tui, &ev) == 1) {
                td_ui_event(&ui, &ev);
                if (!ui.running)
                    break;
            }
            if (took == 0)
                break;
        }
    }

    if (keys_fd >= 0)
        close(keys_fd);
    td_ui_free(&ui);
    tam_tui_close(tui);
    tam_tui_actions_free(actions);
    return 0;
}
