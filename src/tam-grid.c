#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include "tam-grid.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "agg.h"
#include "binds.h"
#include "csv.h"
#include "formats.h"
#include "json.h"
#include "metasheets.h"
#include "plot.h"
#include "ui.h"
#include "version.h"
#include <tam_parse.h>

td_sheet_t *td_demo_sheet(void)
{
    static const char *const names[] = {
        "Alice", "Bob", "Carol", "Dave", "Eve", "Frank", "Grace", "Heidi"
    };
    static const char *const qtys[] = { "12", "7", "31", "0", "18", "5", "42", "9" };
    static const char *const prices[] = {
        "19.99", "4.50", "129.00", "0.00", "8.75", "56.20", "3.10", "77.77"
    };
    static const char *const dates[] = {
        "2024-01-15", "2024-02-01", "2024-02-29", "2024-03-10",
        "2024-04-01", "2024-05-05", "2024-06-30", "2024-07-04"
    };
    static const char *const ratios[] = {
        "0.25", "1.5", "0.333", "2.0", "0.75", "1.0", "0.125", "3.14159"
    };
    static const char *const notes[] = {
        "first", "second", "", "missing note", "hello, world",
        "quoted \"text\"", "tab\there", "last"
    };
    td_sheet_t *s = td_sheet_new("demo", "(built-in)");
    size_t cols[6];

    if (!s)
        return NULL;
    cols[0] = td_sheet_add_col(s, "name", TD_TYPE_STR, -20);
    cols[1] = td_sheet_add_col(s, "qty", TD_TYPE_INT, -8);
    cols[2] = td_sheet_add_col(s, "price", TD_TYPE_CURRENCY, -12);
    cols[3] = td_sheet_add_col(s, "date", TD_TYPE_DATE, -12);
    cols[4] = td_sheet_add_col(s, "ratio", TD_TYPE_FLOAT, -10);
    cols[5] = td_sheet_add_col(s, "notes", TD_TYPE_ANY, -24);
    if (cols[0] == SIZE_MAX || cols[5] == SIZE_MAX) {
        td_sheet_free(s);
        return NULL;
    }
    s->cols[cols[0]].is_key = true;

    for (size_t r = 0; r < sizeof(names) / sizeof(names[0]); r++) {
        size_t row = td_sheet_add_row(s);

        if (row == SIZE_MAX) {
            td_sheet_free(s);
            return NULL;
        }
        td_sheet_set_cell(s, row, cols[0],
                          td_val_parse(td_slice_from_cstr(names[r]),
                                       TD_TYPE_STR));
        td_sheet_set_cell(s, row, cols[1],
                          td_val_parse(td_slice_from_cstr(qtys[r]),
                                       TD_TYPE_INT));
        td_sheet_set_cell(s, row, cols[2],
                          td_val_parse(td_slice_from_cstr(prices[r]),
                                       TD_TYPE_CURRENCY));
        td_sheet_set_cell(s, row, cols[3],
                          td_val_parse(td_slice_from_cstr(dates[r]),
                                       TD_TYPE_DATE));
        td_sheet_set_cell(s, row, cols[4],
                          td_val_parse(td_slice_from_cstr(ratios[r]),
                                       TD_TYPE_FLOAT));
        td_sheet_set_cell(s, row, cols[5],
                          td_val_parse(td_slice_from_cstr(notes[r]),
                                       TD_TYPE_ANY));
    }
    return s;
}

static void td_set_message(char *buf, size_t cap, const char *fmt, ...)
{
    va_list ap;

    if (!buf || cap == 0)
        return;
    va_start(ap, fmt);
    vsnprintf(buf, cap, fmt, ap);
    va_end(ap);
}

static bool td_parse_int_range(const char *text, long min_v, long max_v,
                               long *out)
{
    int64_t v = 0;

    if (!text)
        return false;
    /* Blanks around the number are allowed, as before. */
    while (*text == ' ' || (*text >= '\t' && *text <= '\r'))
        text++;
    size_t n = strlen(text);
    while (n > 0 && (text[n - 1] == ' ' || text[n - 1] == '\t'))
        n--;
    if (tam_parse_i64(text, n, 10, 0, &v) != 0 || v < min_v || v > max_v)
        return false;
    *out = (long)v;
    return true;
}

static bool td_exec_fail(td_exec_ctx_t *ctx, char *err, size_t err_cap,
                         const char *fmt, ...)
{
    char buf[256];
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (err && err_cap > 0)
        snprintf(err, err_cap, "%s", buf);
    if (ctx && ctx->msg && ctx->msg_cap > 0)
        snprintf(ctx->msg, ctx->msg_cap, "%s", buf);
    if (ctx && ctx->msg_err)
        *ctx->msg_err = true;
    return false;
}

static bool td_push_derived_sheet(td_exec_ctx_t *ctx, td_sheet_t *derived,
                                  const char *fallback_err, char *err,
                                  size_t err_cap, const char *noun)
{
    if (!derived)
        return td_exec_fail(ctx, err, err_cap, "%s",
                            fallback_err && fallback_err[0]
                                ? fallback_err
                                : "operation failed");
    if (!td_stack_push(ctx->stack, derived)) {
        td_sheet_free(derived);
        return td_exec_fail(ctx, err, err_cap, "out of memory");
    }
    td_set_message(ctx->msg, ctx->msg_cap, "%s (%zu %s)",
                   noun ? noun : derived->name, derived->nrows,
                   derived->nrows == 1 ? "row" : "rows");
    return true;
}

bool td_exec_action(td_cmd_t cmd, const char *input_arg, td_exec_ctx_t *ctx,
                    char *err, size_t err_cap)
{
    td_sheet_t *s;
    size_t orig_row;
    size_t orig_col;
    int footer_rows;
    int body_rows;
    size_t next;
    bool ok = true;

    if (err && err_cap > 0)
        err[0] = '\0';
    if (!ctx || !ctx->stack)
        return td_exec_fail(ctx, err, err_cap, "missing execution context");

    s = td_stack_active(ctx->stack);
    if (!s)
        return td_exec_fail(ctx, err, err_cap, "no active sheet");

    orig_row = s->cursor_row;
    orig_col = s->cursor_col;
    footer_rows = td_sheet_footer_rows(s, ctx->term_rows > 0 ? ctx->term_rows : 24);
    body_rows = (ctx->term_rows > 3 + footer_rows)
                    ? (ctx->term_rows - 3 - footer_rows)
                    : 21;
    if (body_rows < 1)
        body_rows = 1;

    switch (cmd) {
    case TD_CMD_NONE:
        return true;
    case TD_CMD_LEFT:
        if (s->kind == TD_SHEET_PLOT) {
            td_plot_pan_zoom(s, -1, 0, 1.0, false);
            break;
        }
        next = td_sheet_next_visible_col(s, s->cursor_col, -1);
        if (next != SIZE_MAX)
            s->cursor_col = next;
        break;
    case TD_CMD_RIGHT:
        if (s->kind == TD_SHEET_PLOT) {
            td_plot_pan_zoom(s, 1, 0, 1.0, false);
            break;
        }
        next = td_sheet_next_visible_col(s, s->cursor_col, 1);
        if (next != SIZE_MAX)
            s->cursor_col = next;
        break;
    case TD_CMD_UP:
        if (s->kind == TD_SHEET_PLOT) {
            td_plot_pan_zoom(s, 0, 1, 1.0, false);
            break;
        }
        if (s->cursor_row > 0)
            s->cursor_row--;
        break;
    case TD_CMD_DOWN:
        if (s->kind == TD_SHEET_PLOT) {
            td_plot_pan_zoom(s, 0, -1, 1.0, false);
            break;
        }
        if (s->cursor_row + 1 < s->nrows)
            s->cursor_row++;
        break;
    case TD_CMD_FIRST_COL:
        next = td_sheet_first_visible_col(s);
        if (next != SIZE_MAX)
            s->cursor_col = next;
        break;
    case TD_CMD_LAST_COL:
        next = td_sheet_last_visible_col(s);
        if (next != SIZE_MAX)
            s->cursor_col = next;
        break;
    case TD_CMD_FIRST_ROW:
        s->cursor_row = 0;
        break;
    case TD_CMD_LAST_ROW:
        if (s->nrows)
            s->cursor_row = s->nrows - 1;
        break;
    case TD_CMD_PAGE_DOWN:
        s->cursor_row += (size_t)body_rows;
        if (s->nrows && s->cursor_row >= s->nrows)
            s->cursor_row = s->nrows - 1;
        break;
    case TD_CMD_PAGE_UP:
        if (s->cursor_row > (size_t)body_rows)
            s->cursor_row -= (size_t)body_rows;
        else
            s->cursor_row = 0;
        break;
    case TD_CMD_NEXT_VALUE:
        if (!td_sheet_jump_value(s, 1))
            td_set_message(ctx->msg, ctx->msg_cap, "no different value below");
        break;
    case TD_CMD_PREV_VALUE:
        if (!td_sheet_jump_value(s, -1))
            td_set_message(ctx->msg, ctx->msg_cap, "no different value above");
        break;
    case TD_CMD_NEXT_NULL:
        if (!td_sheet_jump_null(s, 1))
            td_set_message(ctx->msg, ctx->msg_cap, "no blank cell below");
        break;
    case TD_CMD_PREV_NULL:
        if (!td_sheet_jump_null(s, -1))
            td_set_message(ctx->msg, ctx->msg_cap, "no blank cell above");
        break;
    case TD_CMD_MOVE_COL_LEFT:
        if (!td_sheet_move_col(s, s->cursor_col, -1))
            td_set_message(ctx->msg, ctx->msg_cap, "already at leftmost column");
        break;
    case TD_CMD_MOVE_COL_RIGHT:
        if (!td_sheet_move_col(s, s->cursor_col, 1))
            td_set_message(ctx->msg, ctx->msg_cap,
                           "already at rightmost column");
        break;
    case TD_CMD_HIDE_COL:
        if (s->ncols == 0 || s->cursor_col >= s->ncols)
            return td_exec_fail(ctx, err, err_cap, "no column to hide");
        td_sheet_hide_col(s, s->cursor_col);
        td_set_message(ctx->msg, ctx->msg_cap, "column hidden");
        break;
    case TD_CMD_TOGGLE_KEY_COL:
        if (s->ncols == 0 || s->cursor_col >= s->ncols)
            return td_exec_fail(ctx, err, err_cap, "no column");
        td_sheet_toggle_key_col(s, s->cursor_col);
        td_set_message(ctx->msg, ctx->msg_cap, "%s key column",
                       s->cols[s->cursor_col].is_key ? "pinned" : "unpinned");
        break;
    case TD_CMD_AUTOSIZE_COL:
        if (s->ncols == 0 || s->cursor_col >= s->ncols)
            return td_exec_fail(ctx, err, err_cap, "no column");
        td_sheet_autosize_col(s, s->cursor_col);
        td_set_message(ctx->msg, ctx->msg_cap, "column width %d",
                       td_sheet_col_width(s, s->cursor_col));
        break;
    case TD_CMD_AUTOSIZE_ALL_COLS:
        td_sheet_autosize_all_cols(s);
        td_set_message(ctx->msg, ctx->msg_cap, "autosized all columns");
        break;
    case TD_CMD_SET_COL_WIDTH: {
        long width = 0;

        if (s->ncols == 0 || s->cursor_col >= s->ncols)
            return td_exec_fail(ctx, err, err_cap, "no column");
        if (!td_parse_int_range(input_arg, 0, 1000, &width))
            return td_exec_fail(ctx, err, err_cap, "invalid width: %s",
                                input_arg ? input_arg : "");
        if (td_sheet_set_col_width(s, s->cursor_col, (int)width)) {
            if (width == 0)
                td_set_message(ctx->msg, ctx->msg_cap, "column hidden");
            else
                td_set_message(ctx->msg, ctx->msg_cap, "column width %ld",
                               width);
        }
        break;
    }
    case TD_CMD_UNHIDE_ALL_COLS:
        td_sheet_unhide_all_cols(s);
        td_set_message(ctx->msg, ctx->msg_cap, "unhid all columns");
        break;
    case TD_CMD_RENAME_COL:
        if (s->ncols == 0 || s->cursor_col >= s->ncols)
            return td_exec_fail(ctx, err, err_cap, "no column");
        if (!td_sheet_rename_col(s, s->cursor_col, input_arg ? input_arg : ""))
            return td_exec_fail(ctx, err, err_cap, "rename failed");
        td_set_message(ctx->msg, ctx->msg_cap, "renamed column to %s",
                       input_arg ? input_arg : "");
        break;
    case TD_CMD_SAVE_SHEET: {
        char serr[256];
        td_format_t sfmt;
        bool saved;

        if (!input_arg || !input_arg[0])
            return td_exec_fail(ctx, err, err_cap,
                                "save cancelled: empty path");
        sfmt = td_format_from_path(input_arg);
        if (sfmt == TD_FMT_JSON)
            saved = td_json_save_sheet(s, input_arg, false, serr, sizeof(serr));
        else if (sfmt == TD_FMT_JSONL)
            saved = td_json_save_sheet(s, input_arg, true, serr, sizeof(serr));
        else
            saved = td_csv_save_sheet(s, input_arg, '\0', serr, sizeof(serr));
        if (!saved)
            return td_exec_fail(ctx, err, err_cap, "save failed: %s", serr);
        td_set_message(ctx->msg, ctx->msg_cap, "saved %zu rows to %s",
                       s->nrows, input_arg);
        break;
    }
    case TD_CMD_TYPE_ANY:
    case TD_CMD_TYPE_STR:
    case TD_CMD_TYPE_INT:
    case TD_CMD_TYPE_FLOAT:
    case TD_CMD_TYPE_CURRENCY:
    case TD_CMD_TYPE_DATE: {
        td_type_t t = TD_TYPE_ANY;
        const char *label = "any";

        if (s->ncols == 0 || s->cursor_col >= s->ncols)
            return td_exec_fail(ctx, err, err_cap, "no column");
        if (cmd == TD_CMD_TYPE_STR) {
            t = TD_TYPE_STR;
            label = "string";
        } else if (cmd == TD_CMD_TYPE_INT) {
            t = TD_TYPE_INT;
            label = "int";
        } else if (cmd == TD_CMD_TYPE_FLOAT) {
            t = TD_TYPE_FLOAT;
            label = "float";
        } else if (cmd == TD_CMD_TYPE_CURRENCY) {
            t = TD_TYPE_CURRENCY;
            label = "currency";
        } else if (cmd == TD_CMD_TYPE_DATE) {
            t = TD_TYPE_DATE;
            label = "date";
        }
        td_sheet_set_col_type(s, s->cursor_col, t);
        td_set_message(ctx->msg, ctx->msg_cap, "column type %s", label);
        break;
    }
    case TD_CMD_POP_SHEET: {
        td_sheet_t *popped;

        (void)td_cmdlog_record(ctx->cmdlog, s, orig_row, orig_col, cmd,
                               input_arg, NULL);
        popped = td_stack_pop(ctx->stack);
        td_sheet_free(popped);
        if (ctx->stack->len == 0) {
            if (ctx->quit)
                *ctx->quit = true;
        } else {
            td_set_message(ctx->msg, ctx->msg_cap, "sheet closed");
        }
        return true;
    }
    case TD_CMD_QUIT_ALL:
        if (ctx->quit)
            *ctx->quit = true;
        break;
    case TD_CMD_SELECT_ROW:
        if (s->nrows > 0 && s->cursor_row < s->nrows)
            td_sheet_select_row(s, s->row_order[s->cursor_row]);
        break;
    case TD_CMD_UNSELECT_ROW:
        if (s->nrows > 0 && s->cursor_row < s->nrows)
            td_sheet_unselect_row(s, s->row_order[s->cursor_row]);
        break;
    case TD_CMD_TOGGLE_ROW:
        if (s->nrows > 0 && s->cursor_row < s->nrows)
            td_sheet_toggle_row(s, s->row_order[s->cursor_row]);
        break;
    case TD_CMD_SELECT_ALL:
        td_sheet_select_all(s);
        break;
    case TD_CMD_UNSELECT_ALL:
        td_sheet_unselect_all(s);
        break;
    case TD_CMD_TOGGLE_ALL:
        td_sheet_toggle_all(s);
        break;
    case TD_CMD_SELECT_REGEX:
    case TD_CMD_UNSELECT_REGEX:
    case TD_CMD_SELECT_ALL_REGEX:
    case TD_CMD_UNSELECT_ALL_REGEX: {
        bool all_cols = cmd == TD_CMD_SELECT_ALL_REGEX ||
                        cmd == TD_CMD_UNSELECT_ALL_REGEX;
        bool select = cmd == TD_CMD_SELECT_REGEX ||
                      cmd == TD_CMD_SELECT_ALL_REGEX;
        size_t matched = 0;
        char rerr[256];

        if (!input_arg || !input_arg[0])
            return td_exec_fail(ctx, err, err_cap, "empty regex");
        if (!td_sheet_select_regex(s, input_arg, all_cols, select, &matched,
                                   rerr, sizeof(rerr)))
            return td_exec_fail(ctx, err, err_cap, "invalid regex: %s", rerr);
        td_set_message(ctx->msg, ctx->msg_cap, "%s %zu %s",
                       select ? "selected" : "unselected", matched,
                       matched == 1 ? "row" : "rows");
        break;
    }
    case TD_CMD_SEARCH_FWD:
    case TD_CMD_SEARCH_BWD:
    case TD_CMD_SEARCH_ALL_FWD:
    case TD_CMD_SEARCH_ALL_BWD: {
        int dir = (cmd == TD_CMD_SEARCH_FWD || cmd == TD_CMD_SEARCH_ALL_FWD)
                      ? 1
                      : -1;
        bool all_cols = cmd == TD_CMD_SEARCH_ALL_FWD ||
                        cmd == TD_CMD_SEARCH_ALL_BWD;
        char serr[256];

        if (!td_sheet_search(s, input_arg, dir, all_cols, serr, sizeof(serr)))
            return td_exec_fail(ctx, err, err_cap, "%s", serr);
        break;
    }
    case TD_CMD_SEARCH_NEXT:
    case TD_CMD_SEARCH_PREV: {
        char serr[256];
        int dir_mult = cmd == TD_CMD_SEARCH_NEXT ? 1 : -1;

        if (!td_sheet_search_next(s, dir_mult, serr, sizeof(serr)))
            return td_exec_fail(ctx, err, err_cap, "%s", serr);
        break;
    }
    case TD_CMD_DUP_SELECTED: {
        td_sheet_t *dup;

        if (s->nselected == 0)
            return td_exec_fail(ctx, err, err_cap, "no rows selected");
        dup = td_sheet_dup_selected(s, "[selected]");
        if (!dup || !td_stack_push(ctx->stack, dup)) {
            td_sheet_free(dup);
            return td_exec_fail(ctx, err, err_cap,
                                "duplicate failed: out of memory");
        }
        td_set_message(ctx->msg, ctx->msg_cap, "pushed %zu selected %s",
                       dup->nrows, dup->nrows == 1 ? "row" : "rows");
        break;
    }
    case TD_CMD_DELETE_ROW:
        if (s->nrows == 0 || s->cursor_row >= s->nrows)
            return td_exec_fail(ctx, err, err_cap, "no rows to delete");
        if (s->kind == TD_SHEET_SHEETS) {
            char derr[256];

            if (!td_meta_sheets_drop_row(s, ctx->stack, s->cursor_row,
                                          derr, sizeof(derr)))
                return td_exec_fail(ctx, err, err_cap, "%s", derr);
            td_set_message(ctx->msg, ctx->msg_cap, "dropped sheet");
            break;
        }
        if (ctx->clip)
            (void)td_clipboard_yank_row(ctx->clip, s, s->cursor_row);
        if (td_sheet_delete_row(s, s->cursor_row))
            td_set_message(ctx->msg, ctx->msg_cap, "deleted 1 row");
        break;
    case TD_CMD_DELETE_SELECTED: {
        size_t n;

        if (s->nselected == 0)
            return td_exec_fail(ctx, err, err_cap, "no rows selected");
        if (ctx->clip)
            (void)td_clipboard_yank_selected(ctx->clip, s);
        n = td_sheet_delete_selected(s);
        td_set_message(ctx->msg, ctx->msg_cap, "deleted %zu selected %s", n,
                       n == 1 ? "row" : "rows");
        break;
    }
    case TD_CMD_SORT_ASC:
    case TD_CMD_SORT_DESC: {
        bool desc = cmd == TD_CMD_SORT_DESC;

        if (s->ncols == 0 || s->cursor_col >= s->ncols)
            return td_exec_fail(ctx, err, err_cap, "no column");
        if (td_sheet_sort_col(s, s->cursor_col, desc)) {
            const char *cname = s->cols[s->cursor_col].name
                                    ? s->cols[s->cursor_col].name
                                    : "";

            td_set_message(ctx->msg, ctx->msg_cap, "sorted %s by %s",
                           desc ? "descending" : "ascending", cname);
        }
        break;
    }
    case TD_CMD_SORT_KEYS_ASC:
    case TD_CMD_SORT_KEYS_DESC: {
        bool desc = cmd == TD_CMD_SORT_KEYS_DESC;
        bool has_keys = false;

        if (s->ncols == 0)
            return td_exec_fail(ctx, err, err_cap, "no column");
        for (size_t c = 0; c < s->ncols; c++) {
            if (s->cols[c].is_key && s->cols[c].width != 0) {
                has_keys = true;
                break;
            }
        }
        if (td_sheet_sort_keys(s, desc)) {
            if (has_keys) {
                td_set_message(ctx->msg, ctx->msg_cap,
                               "sorted %s by key columns",
                               desc ? "descending" : "ascending");
            } else {
                const char *cname = s->cols[s->cursor_col].name
                                        ? s->cols[s->cursor_col].name
                                        : "";

                td_set_message(ctx->msg, ctx->msg_cap, "sorted %s by %s",
                               desc ? "descending" : "ascending", cname);
            }
        }
        break;
    }
    case TD_CMD_EDIT_CELL:
        if (s->nrows == 0 || s->ncols == 0 ||
            s->cursor_row >= s->nrows || s->cursor_col >= s->ncols)
            return td_exec_fail(ctx, err, err_cap, "no cell to edit");
        if (!td_sheet_edit_cell(s, s->cursor_row, s->cursor_col,
                                input_arg ? input_arg : ""))
            return td_exec_fail(ctx, err, err_cap, "edit failed");
        if (s->kind == TD_SHEET_COLS) {
            char cerr[256];

            if (!td_meta_cols_apply_edit(s, ctx->stack, s->cursor_row,
                                         s->cursor_col, cerr, sizeof(cerr))) {
                (void)td_sheet_undo(s, NULL, 0);
                return td_exec_fail(ctx, err, err_cap, "%s", cerr);
            }
            td_set_message(ctx->msg, ctx->msg_cap, "updated column");
        } else if (s->kind == TD_SHEET_OPTIONS && ctx->opts) {
            char oerr[256];

            if (!td_meta_options_apply_edit(s, ctx->opts, s->cursor_row,
                                            s->cursor_col, oerr, sizeof(oerr))) {
                return td_exec_fail(ctx, err, err_cap, "%s", oerr);
            }
            td_set_message(ctx->msg, ctx->msg_cap, "saved option");
        }
        break;
    case TD_CMD_EDIT_SELECTED: {
        size_t n;

        if (s->nselected == 0)
            return td_exec_fail(ctx, err, err_cap, "no rows selected");
        if (s->ncols == 0 || s->cursor_col >= s->ncols)
            return td_exec_fail(ctx, err, err_cap, "no column");
        n = td_sheet_edit_selected(s, s->cursor_col,
                                   input_arg ? input_arg : "");
        td_set_message(ctx->msg, ctx->msg_cap, "updated %zu selected %s", n,
                       n == 1 ? "row" : "rows");
        break;
    }
    case TD_CMD_CLEAR_CELL:
        if (s->nrows == 0 || s->ncols == 0 ||
            s->cursor_row >= s->nrows || s->cursor_col >= s->ncols)
            return td_exec_fail(ctx, err, err_cap, "no cell to clear");
        if (td_sheet_clear_cell(s, s->cursor_row, s->cursor_col))
            td_set_message(ctx->msg, ctx->msg_cap, "cleared cell");
        break;
    case TD_CMD_CLEAR_SELECTED: {
        size_t n;

        if (s->nselected == 0)
            return td_exec_fail(ctx, err, err_cap, "no rows selected");
        if (s->ncols == 0 || s->cursor_col >= s->ncols)
            return td_exec_fail(ctx, err, err_cap, "no column");
        n = td_sheet_clear_selected(s, s->cursor_col);
        td_set_message(ctx->msg, ctx->msg_cap, "cleared %zu selected %s", n,
                       n == 1 ? "cell" : "cells");
        break;
    }
    case TD_CMD_ADD_ROW: {
        size_t vis_pos = s->nrows == 0 ? 0 : (s->cursor_row + 1);

        if (!td_sheet_insert_rows(s, vis_pos, 1))
            return td_exec_fail(ctx, err, err_cap, "add row failed");
        td_set_message(ctx->msg, ctx->msg_cap, "added 1 row");
        break;
    }
    case TD_CMD_ADD_ROWS: {
        long count = 0;
        size_t vis_pos = s->nrows == 0 ? 0 : (s->cursor_row + 1);

        if (!td_parse_int_range(input_arg, 1, 100000, &count))
            return td_exec_fail(ctx, err, err_cap, "invalid row count: %s",
                                input_arg ? input_arg : "");
        if (!td_sheet_insert_rows(s, vis_pos, (size_t)count))
            return td_exec_fail(ctx, err, err_cap, "add rows failed");
        td_set_message(ctx->msg, ctx->msg_cap, "added %ld %s", count,
                       count == 1 ? "row" : "rows");
        break;
    }
    case TD_CMD_ADD_COL: {
        size_t idx = td_sheet_append_blank_col(s);

        if (idx == SIZE_MAX)
            return td_exec_fail(ctx, err, err_cap, "add column failed");
        td_set_message(ctx->msg, ctx->msg_cap, "added column %s",
                       s->cols[idx].name);
        break;
    }
    case TD_CMD_DUP_ROW:
        if (s->nrows == 0 || s->cursor_row >= s->nrows)
            return td_exec_fail(ctx, err, err_cap, "no row to duplicate");
        if (!td_sheet_dup_row(s, s->cursor_row))
            return td_exec_fail(ctx, err, err_cap, "duplicate row failed");
        td_set_message(ctx->msg, ctx->msg_cap, "duplicated row");
        break;
    case TD_CMD_DUP_COL:
        if (s->ncols == 0 || s->cursor_col >= s->ncols)
            return td_exec_fail(ctx, err, err_cap, "no column to duplicate");
        if (!td_sheet_dup_col(s, s->cursor_col))
            return td_exec_fail(ctx, err, err_cap, "duplicate column failed");
        td_set_message(ctx->msg, ctx->msg_cap, "duplicated column");
        break;
    case TD_CMD_YANK_ROW:
        if (s->nrows == 0 || s->cursor_row >= s->nrows)
            return td_exec_fail(ctx, err, err_cap, "no row to yank");
        if (!ctx->clip ||
            !td_clipboard_yank_row(ctx->clip, s, s->cursor_row))
            return td_exec_fail(ctx, err, err_cap, "yank failed");
        td_set_message(ctx->msg, ctx->msg_cap, "yanked 1 row");
        break;
    case TD_CMD_YANK_SELECTED: {
        size_t n;

        if (s->nselected == 0)
            return td_exec_fail(ctx, err, err_cap, "no rows selected");
        n = ctx->clip ? td_clipboard_yank_selected(ctx->clip, s) : 0;
        if (n == 0)
            return td_exec_fail(ctx, err, err_cap, "yank failed");
        td_set_message(ctx->msg, ctx->msg_cap, "yanked %zu selected %s", n,
                       n == 1 ? "row" : "rows");
        break;
    }
    case TD_CMD_YANK_CELL:
        if (s->nrows == 0 || s->ncols == 0 ||
            s->cursor_row >= s->nrows || s->cursor_col >= s->ncols)
            return td_exec_fail(ctx, err, err_cap, "no cell to yank");
        if (!ctx->clip ||
            !td_clipboard_yank_cell(ctx->clip, s, s->cursor_row, s->cursor_col))
            return td_exec_fail(ctx, err, err_cap, "yank failed");
        td_set_message(ctx->msg, ctx->msg_cap, "yanked cell");
        break;
    case TD_CMD_YANK_SELECTED_CELLS: {
        size_t n;

        if (s->nselected == 0)
            return td_exec_fail(ctx, err, err_cap, "no rows selected");
        if (s->ncols == 0 || s->cursor_col >= s->ncols)
            return td_exec_fail(ctx, err, err_cap, "no column");
        n = ctx->clip ? td_clipboard_yank_selected_cells(ctx->clip, s,
                                                         s->cursor_col)
                      : 0;
        if (n == 0)
            return td_exec_fail(ctx, err, err_cap, "yank failed");
        td_set_message(ctx->msg, ctx->msg_cap, "yanked %zu %s", n,
                       n == 1 ? "cell" : "cells");
        break;
    }
    case TD_CMD_PASTE_AFTER:
    case TD_CMD_PASTE_BEFORE:
    case TD_CMD_PASTE_CELL: {
        bool after = cmd != TD_CMD_PASTE_BEFORE;
        bool force_cell = cmd == TD_CMD_PASTE_CELL;
        size_t pasted = 0;
        char perr[256];

        if (!td_sheet_paste(s, ctx->clip, after, force_cell, &pasted,
                            perr, sizeof(perr)))
            return td_exec_fail(ctx, err, err_cap, "%s", perr);
        td_set_message(ctx->msg, ctx->msg_cap, "pasted %zu %s", pasted,
                       pasted == 1 ? "item" : "items");
        break;
    }
    case TD_CMD_UNDO: {
        char desc[64];

        if (!td_sheet_undo(s, desc, sizeof(desc)))
            return td_exec_fail(ctx, err, err_cap, "nothing to undo");
        td_set_message(ctx->msg, ctx->msg_cap, "undid: %s", desc);
        break;
    }
    case TD_CMD_REDO: {
        char desc[64];

        if (!td_sheet_redo(s, desc, sizeof(desc)))
            return td_exec_fail(ctx, err, err_cap, "nothing to redo");
        td_set_message(ctx->msg, ctx->msg_cap, "redid: %s", desc);
        break;
    }
    case TD_CMD_SHOW_CMDLOG: {
        td_sheet_t *cl = td_cmdlog_to_sheet(ctx->cmdlog);

        if (!cl)
            return td_exec_fail(ctx, err, err_cap,
                                "cmdlog failed: out of memory");
        if (s->name && strcmp(s->name, "cmdlog") == 0)
            td_sheet_free(td_stack_pop(ctx->stack));
        if (!td_stack_push(ctx->stack, cl)) {
            td_sheet_free(cl);
            return td_exec_fail(ctx, err, err_cap,
                                "cmdlog failed: out of memory");
        }
        td_set_message(ctx->msg, ctx->msg_cap, "command log (%zu %s)",
                       cl->nrows, cl->nrows == 1 ? "entry" : "entries");
        return true;
    }
    case TD_CMD_FREQ_COL: {
        char ferr[256];
        td_sheet_t *freq;

        if (s->ncols == 0 || s->cursor_col >= s->ncols)
            return td_exec_fail(ctx, err, err_cap, "no column");
        freq = td_agg_freq_sheet(s, &s->cursor_col, 1, ferr, sizeof(ferr));
        ok = td_push_derived_sheet(ctx, freq, ferr, err, err_cap,
                                   "frequency table");
        break;
    }
    case TD_CMD_FREQ_KEYS: {
        char ferr[256];
        size_t *keys = NULL;
        size_t nkeys = 0;
        td_sheet_t *freq;

        if (s->ncols == 0)
            return td_exec_fail(ctx, err, err_cap, "no column");
        keys = malloc(s->ncols * sizeof(*keys));
        if (!keys)
            return td_exec_fail(ctx, err, err_cap, "out of memory");
        for (size_t c = 0; c < s->ncols; c++) {
            if (s->cols[c].is_key && s->cols[c].width != 0)
                keys[nkeys++] = c;
        }
        if (nkeys == 0 && s->cursor_col < s->ncols)
            keys[nkeys++] = s->cursor_col;
        freq = td_agg_freq_sheet(s, keys, nkeys, ferr, sizeof(ferr));
        free(keys);
        ok = td_push_derived_sheet(ctx, freq, ferr, err, err_cap,
                                   "frequency table");
        break;
    }
    case TD_CMD_AGGREGATOR: {
        char msg_buf[256] = "";
        char aerr[256] = "";

        if (s->ncols == 0 || s->cursor_col >= s->ncols)
            return td_exec_fail(ctx, err, err_cap, "no column");
        if (!td_sheet_toggle_agg(s, s->cursor_col, input_arg, msg_buf,
                                 sizeof(msg_buf), aerr, sizeof(aerr)))
            return td_exec_fail(ctx, err, err_cap, "%s", aerr);
        td_set_message(ctx->msg, ctx->msg_cap, "%s", msg_buf);
        break;
    }
    case TD_CMD_AGGREGATOR_ONE: {
        td_agg_kind_t ak;
        td_val_t v;
        td_type_t rt;
        char vbuf[256];
        const char *cname;

        if (s->ncols == 0 || s->cursor_col >= s->ncols)
            return td_exec_fail(ctx, err, err_cap, "no column");
        if (!td_agg_parse(input_arg, &ak))
            return td_exec_fail(ctx, err, err_cap, "unknown aggregator: %s",
                                input_arg ? input_arg : "");
        v = td_agg_compute_rows(s, s->cursor_col, NULL, 0, ak);
        rt = td_agg_result_type(ak, s->cols[s->cursor_col].type);
        cname = s->cols[s->cursor_col].name ? s->cols[s->cursor_col].name : "";
        if (v.type == TD_TYPE_NULL && td_agg_is_numeric_only(ak) &&
            !td_type_is_numeric(s->cols[s->cursor_col].type)) {
            td_set_message(ctx->msg, ctx->msg_cap,
                           "%s %s = (untyped: set # / %% / $)",
                           cname, td_agg_name(ak));
        } else if (v.type == TD_TYPE_NULL) {
            td_set_message(ctx->msg, ctx->msg_cap, "%s %s = (null)",
                           cname, td_agg_name(ak));
        } else {
            (void)td_val_format(v, rt, vbuf, sizeof(vbuf));
            td_set_message(ctx->msg, ctx->msg_cap, "%s %s = %s",
                           cname, td_agg_name(ak), vbuf);
        }
        break;
    }
    case TD_CMD_DESCRIBE: {
        char derr[256];
        td_sheet_t *desc = td_agg_describe_sheet(s, derr, sizeof(derr));

        ok = td_push_derived_sheet(ctx, desc, derr, err, err_cap,
                                   "describe sheet");
        break;
    }
    case TD_CMD_PIVOT: {
        char perr[256];
        td_sheet_t *piv;

        if (s->ncols == 0 || s->cursor_col >= s->ncols)
            return td_exec_fail(ctx, err, err_cap, "no column");
        piv = td_agg_pivot_sheet(s, s->cursor_col, perr, sizeof(perr));
        ok = td_push_derived_sheet(ctx, piv, perr, err, err_cap,
                                   "pivot sheet");
        break;
    }
    case TD_CMD_MELT: {
        char merr[256];
        td_sheet_t *melt = td_agg_melt_sheet(s, merr, sizeof(merr));

        ok = td_push_derived_sheet(ctx, melt, merr, err, err_cap,
                                   "melt sheet");
        break;
    }
    case TD_CMD_JOIN: {
        td_join_kind_t jk;
        char jerr[256];
        td_sheet_t *joined;

        if (ctx->stack->len < 2)
            return td_exec_fail(ctx, err, err_cap,
                                "need at least 2 sheets on stack to join");
        if (!td_join_parse(input_arg, &jk))
            return td_exec_fail(
                ctx, err, err_cap,
                "invalid join type: %s (use inner/outer/full/diff/append/extend)",
                input_arg ? input_arg : "");
        joined = td_agg_join_sheets(ctx->stack->sheets[ctx->stack->len - 2],
                                    ctx->stack->sheets[ctx->stack->len - 1],
                                    jk, jerr, sizeof(jerr));
        ok = td_push_derived_sheet(ctx, joined, jerr, err, err_cap,
                                   "joined sheet");
        break;
    }
    case TD_CMD_DIVE_ROW: {
        char derr[256];

        if (s->kind == TD_SHEET_SHEETS) {
            (void)td_meta_dive_row(s, ctx->stack, ctx->csv_opts, NULL,
                                   derr, sizeof(derr));
            td_set_message(ctx->msg, ctx->msg_cap, "switched sheet");
            break;
        }
        if (s->kind == TD_SHEET_DIR) {
            td_sheet_t *child = td_meta_dive_row(s, ctx->stack, ctx->csv_opts,
                                                 NULL, derr, sizeof(derr));

            ok = td_push_derived_sheet(ctx, child, derr, err, err_cap,
                                       "opened entry");
            break;
        }
        if (s->kind == TD_SHEET_HELP) {
            int hcmd = 0;

            (void)td_meta_dive_row(s, ctx->stack, ctx->csv_opts, &hcmd,
                                   derr, sizeof(derr));
            if (hcmd != 0 && hcmd != TD_CMD_SHOW_HELP &&
                hcmd != TD_CMD_COMMAND_PALETTE) {
                const td_cmd_meta_t *cm = td_cmd_meta((td_cmd_t)hcmd);

                if (cm && !cm->takes_input) {
                    td_sheet_t *popped = td_stack_pop(ctx->stack);

                    td_sheet_free(popped);
                    return td_exec_action((td_cmd_t)hcmd, NULL, ctx, err, err_cap);
                }
            }
            break;
        }
        td_sheet_t *child = td_agg_dive_row(s, ctx->stack, derr, sizeof(derr));

        ok = td_push_derived_sheet(ctx, child, derr, err, err_cap,
                                   "filtered rows");
        break;
    }
    case TD_CMD_ADD_COL_EXPR: {
        char eerr[256];
        size_t pos = s->ncols == 0 ? 0 : (s->cursor_col + 1);

        if (pos > s->ncols)
            pos = s->ncols;
        if (!td_sheet_add_expr_col(s, pos, input_arg, eerr, sizeof(eerr)))
            return td_exec_fail(ctx, err, err_cap, "expr failed: %s", eerr);
        td_set_message(ctx->msg, ctx->msg_cap, "added computed column %s",
                       s->cols[pos].name ? s->cols[pos].name : "");
        break;
    }
    case TD_CMD_SET_COL_EXPR: {
        char eerr[256];
        size_t n;

        if (s->nselected == 0)
            return td_exec_fail(ctx, err, err_cap, "no rows selected");
        if (s->ncols == 0 || s->cursor_col >= s->ncols)
            return td_exec_fail(ctx, err, err_cap, "no column");
        n = td_sheet_set_selected_expr(s, s->cursor_col, input_arg,
                                       eerr, sizeof(eerr));
        if (n == 0)
            return td_exec_fail(ctx, err, err_cap, "expr failed: %s", eerr);
        td_set_message(ctx->msg, ctx->msg_cap, "updated %zu selected %s", n,
                       n == 1 ? "row" : "rows");
        break;
    }
    case TD_CMD_SPLIT_COL_DELIM: {
        char serr[256];
        size_t added = 0;

        if (s->ncols == 0 || s->cursor_col >= s->ncols)
            return td_exec_fail(ctx, err, err_cap, "no column");
        if (!td_sheet_split_col_delim(s, s->cursor_col, input_arg, &added,
                                      serr, sizeof(serr)))
            return td_exec_fail(ctx, err, err_cap, "split failed: %s", serr);
        td_set_message(ctx->msg, ctx->msg_cap, "split into %zu %s", added,
                       added == 1 ? "column" : "columns");
        break;
    }
    case TD_CMD_SPLIT_COL_REGEX: {
        char serr[256];
        size_t added = 0;

        if (s->ncols == 0 || s->cursor_col >= s->ncols)
            return td_exec_fail(ctx, err, err_cap, "no column");
        if (!td_sheet_split_col_regex(s, s->cursor_col, input_arg, &added,
                                      serr, sizeof(serr)))
            return td_exec_fail(ctx, err, err_cap, "capture failed: %s", serr);
        td_set_message(ctx->msg, ctx->msg_cap, "extracted %zu %s", added,
                       added == 1 ? "column" : "columns");
        break;
    }
    case TD_CMD_SHOW_SHEETS:
    case TD_CMD_SHOW_ALL_SHEETS: {
        td_sheet_t *ms = td_meta_sheets_build(ctx->stack,
                                               cmd == TD_CMD_SHOW_ALL_SHEETS);

        ok = td_push_derived_sheet(ctx, ms, "cannot build sheets metasheet",
                                   err, err_cap, "sheets metasheet");
        break;
    }
    case TD_CMD_SHOW_COLS:
    case TD_CMD_SHOW_ALL_COLS: {
        td_sheet_t *mc = td_meta_cols_build(ctx->stack,
                                             cmd == TD_CMD_SHOW_ALL_COLS);

        ok = td_push_derived_sheet(ctx, mc, "cannot build columns metasheet",
                                   err, err_cap, "columns metasheet");
        break;
    }
    case TD_CMD_SHOW_OPTIONS: {
        td_sheet_t *mo = td_meta_options_build(ctx->opts);

        ok = td_push_derived_sheet(ctx, mo, "cannot build options metasheet",
                                   err, err_cap, "options metasheet");
        break;
    }
    case TD_CMD_SHOW_HELP: {
        td_sheet_t *on = td_stack_active(ctx->stack);
        if (on && on->kind == TD_SHEET_HELP) { /* the Guide key closes it */
            td_sheet_free(td_stack_pop(ctx->stack));
            break;
        }
        td_sheet_t *mh = td_meta_help_build();

        ok = td_push_derived_sheet(ctx, mh, "cannot build help sheet",
                                   err, err_cap, "help");
        break;
    }
    case TD_CMD_COMMAND_PALETTE:
        break;
    case TD_CMD_PLOT_COL:
    case TD_CMD_PLOT_ALL: {
        char perr[256];
        td_sheet_t *mp = td_plot_sheet_build(s, cmd == TD_CMD_PLOT_ALL,
                                             perr, sizeof(perr));

        ok = td_push_derived_sheet(ctx, mp, perr, err, err_cap, "plot");
        break;
    }
    case TD_CMD_REDRAW:
        return true;
    }

    if (ok && ctx->cmdlog)
        (void)td_cmdlog_record(ctx->cmdlog, s, orig_row, orig_col, cmd,
                               input_arg, NULL);
    return ok;
}

#ifndef TD_TAM_GRID_NO_MAIN

static void td_usage(FILE *out)
{
    fprintf(out,
        "usage: tam-grid [options] [file ...]\n"
        "\n"
        "Options:\n"
        "  -d, --delimiter CHAR  explicit field delimiter (use \\t for tab)\n"
        "      --csv             force comma-delimited CSV\n"
        "      --tsv             force tab-delimited TSV\n"
        "      --json            force JSON loader\n"
        "      --jsonl           force JSON Lines loader\n"
        "      --ini             force INI key-value loader\n"
        "      --fwf             force fixed-width table loader\n"
        "      --ps              load process table via tam_exec\n"
        "      --config FILE     override config.ini path\n"
        "      --no-header       treat first row as data (col1, col2, ...)\n"
        "  -p, --play FILE       replay commands from a .vd / .tsv script\n"
        "  -b, --batch           exit after -p replay without opening the TUI\n"
        "      --demo            open the built-in sample sheet\n"
        "      --binds           print the keys in effect, tab-separated\n"
        "  -v, --version         print version information\n"
        "  -h, --help            show this help\n"
        "\n"
        "Pass '-' or pipe data on stdin to read from standard input.\n"
        "\n"
        "Keybindings:\n"
        "  h j k l / arrows      move the cursor\n"
        "  Home End / ,h ,l ,, G first/last column, first/last row\n"
        "  PageDown Space / PageUp b  page down / page up\n"
        "  < / >                 previous / next distinct value in column\n"
        "  { / }                 previous / next blank cell in column\n"
        "  H / L                 move column left / right\n"
        "  s u t                 select / unselect / toggle current row\n"
        "  ,s ,u ,t              select / unselect / toggle all rows\n"
        "  | \\ ,| ,\\             select / unselect rows by regex (col / all)\n"
        "  Ctrl+F / ? ,/ ,? n N  regex search (fwd/bwd, col/all, next/prev)\n"
        "  \"                     duplicate selected rows into new sheet\n"
        "  e / ,e                edit cell / set selected cells in column\n"
        "  zd / ,zd              clear cell / clear selected cells\n"
        "  a / ,a / za           add blank row / N rows / blank column\n"
        "  = / ,=                add computed expr column / set selected by expr\n"
        "  : / ;                 split column by delimiter / regex capture groups\n"
        "  ,\" / z\"               duplicate current row / column in-place\n"
        "  d / ,d                delete current row / selected rows (yanks)\n"
        "  y / ,y / zy / ,zy     yank row / selected rows / cell / selected cells\n"
        "  p / P / zp            paste after / before / into cell(s)\n"
        "  U / R                 undo / redo last action on active sheet\n"
        "  D                     open Command Log sheet (cmdlog)\n"
        "  F / ,F / Enter        frequency table (col / keys) / dive into bin\n"
        "  + / z+                attach persistent / calculate one-off aggregator\n"
        "  I                     open Describe statistical summary sheet\n"
        "  W / M                 pivot by key & cursor col / melt wide table\n"
        "  &                     join top two sheets (inner/outer/full/diff/append/extend)\n"
        "  [ ] / ,[ ,]           sort asc / desc (current col / key cols)\n"
        "  !                     pin or unpin the current column as a key\n"
        "  - / ,v                hide current column / unhide all columns\n"
        "  _ / ,_ / z_           autosize column / all columns / set width\n"
        "  ^                     rename the current column\n"
        "  # %% $ @ ~ z~          set column type (int, float, currency,\n"
        "                        date, string, any)\n"
        "  S / ,S / C / ,C / O   open Sheets, Columns, or Options metasheet\n"
        "  . / ,.                terminal scatter plot / bar chart\n"
        "  Ctrl+E / g / Ctrl+G   open Commands menu / Guide\n"
        "  Ctrl+S                save sheet atomically to CSV/TSV/JSON/JSONL/.vd\n"
        "  q / Ctrl+Q / ,q       close sheet / quit tam-grid\n"
        "  Ctrl+L / Ctrl+P       full redraw / pause\n");
}

static bool td_parse_delimiter_arg(const char *arg, char *out)
{
    if (!arg || !arg[0])
        return false;
    if (strcmp(arg, "\\t") == 0) {
        *out = '\t';
        return true;
    }
    if (arg[1] == '\0') {
        *out = arg[0];
        return true;
    }
    return false;
}

static bool td_replay_exec_cb(td_cmd_t cmd, const char *input, void *ctx,
                              char *err, size_t err_cap)
{
    return td_exec_action(cmd, input, (td_exec_ctx_t *)ctx, err, err_cap);
}

static void td_cleanup_early(const char **files, td_options_t *opts,
                             td_clipboard_t *clip, td_cmdlog_t *cmdlog)
{
    free((void *)files);
    td_options_free(opts);
    td_clipboard_free(clip);
    td_cmdlog_free(cmdlog);
}

int main(int argc, char **argv)
{
    bool demo = false;
    bool batch = false;
    bool ps_mode = false;
    bool stop_flags = false;
    const char *play_path = NULL;
    const char *config_path = NULL;
    td_format_t forced_fmt = TD_FMT_AUTO;
    td_csv_opts_t csv_opts;
    td_options_t opts;
    const char **files = NULL;
    size_t nfiles = 0;
    td_stack_t stack = { 0 };
    td_clipboard_t clip;
    td_cmdlog_t cmdlog;
    td_exec_ctx_t exec_ctx;
    char msg[512] = "";
    char err[256] = "";
    bool msg_err = false;
    bool quit = false;
    int rc = 0;

    td_csv_opts_default(&csv_opts);
    td_options_init(&opts);
    td_clipboard_init(&clip);
    td_cmdlog_init(&cmdlog);
    if (argc > 1) {
        files = calloc((size_t)argc, sizeof(*files));
        if (!files) {
            fprintf(stderr, "tam-grid: out of memory\n");
            td_cleanup_early(files, &opts, &clip, &cmdlog);
            return 1;
        }
    }

    for (int i = 1; i < argc; i++) {
        const char *arg = argv[i];

        if (!stop_flags && strcmp(arg, "--") == 0) {
            stop_flags = true;
            continue;
        }
        if (!stop_flags && arg[0] == '-' && arg[1] != '\0') {
            if (strcmp(arg, "--version") == 0 || strcmp(arg, "-v") == 0) {
                if (td_build_id()[0])
                    printf("tam-grid %s (%s)\n", td_version(), td_build_id());
                else
                    printf("tam-grid %s\n", td_version());
                td_cleanup_early(files, &opts, &clip, &cmdlog);
                return 0;
            }
            if (strcmp(arg, "--help") == 0 || strcmp(arg, "-h") == 0) {
                td_usage(stdout);
                td_cleanup_early(files, &opts, &clip, &cmdlog);
                return 0;
            }
            if (strcmp(arg, "--binds") == 0) {
                char berr[160] = "";
                tam_tui_actions_t *actions = td_actions_new(true, berr,
                                                            sizeof(berr));
                int brc = 1;

                if (actions) {
                    brc = (td_binds_print(actions, stdout) == 0 &&
                           fflush(stdout) == 0) ? 0 : 1;
                    tam_tui_actions_free(actions);
                } else {
                    fprintf(stderr, "tam-grid: %s\n",
                            berr[0] ? berr : "cannot load bindings");
                }
                td_cleanup_early(files, &opts, &clip, &cmdlog);
                return brc;
            }
            if (strcmp(arg, "--demo") == 0) {
                demo = true;
                continue;
            }
            if (strcmp(arg, "--batch") == 0 || strcmp(arg, "-b") == 0) {
                batch = true;
                continue;
            }
            if (strcmp(arg, "--csv") == 0) {
                csv_opts.delimiter = ',';
                csv_opts.strict_tsv = false;
                forced_fmt = TD_FMT_CSV;
                continue;
            }
            if (strcmp(arg, "--tsv") == 0) {
                csv_opts.delimiter = '\t';
                forced_fmt = TD_FMT_TSV;
                continue;
            }
            if (strcmp(arg, "--json") == 0) {
                forced_fmt = TD_FMT_JSON;
                continue;
            }
            if (strcmp(arg, "--jsonl") == 0) {
                forced_fmt = TD_FMT_JSONL;
                continue;
            }
            if (strcmp(arg, "--ini") == 0) {
                forced_fmt = TD_FMT_INI;
                continue;
            }
            if (strcmp(arg, "--fwf") == 0) {
                forced_fmt = TD_FMT_FWF;
                continue;
            }
            if (strcmp(arg, "--ps") == 0) {
                ps_mode = true;
                continue;
            }
            if (strcmp(arg, "--config") == 0) {
                if (i + 1 >= argc || !argv[i + 1][0]) {
                    fprintf(stderr, "tam-grid: --config requires a file path\n");
                    td_cleanup_early(files, &opts, &clip, &cmdlog);
                    return 2;
                }
                config_path = argv[++i];
                continue;
            }
            if (strcmp(arg, "--no-header") == 0) {
                csv_opts.has_header = false;
                continue;
            }
            if (strcmp(arg, "-p") == 0 || strcmp(arg, "--play") == 0) {
                if (i + 1 >= argc || !argv[i + 1][0]) {
                    fprintf(stderr, "tam-grid: %s requires a script path\n",
                            arg);
                    td_cleanup_early(files, &opts, &clip, &cmdlog);
                    return 2;
                }
                play_path = argv[++i];
                continue;
            }
            if (strncmp(arg, "--play=", 7) == 0) {
                if (!arg[7]) {
                    fprintf(stderr, "tam-grid: --play requires a script path\n");
                    td_cleanup_early(files, &opts, &clip, &cmdlog);
                    return 2;
                }
                play_path = arg + 7;
                continue;
            }
            if (strcmp(arg, "-d") == 0 || strcmp(arg, "--delimiter") == 0) {
                if (i + 1 >= argc ||
                    !td_parse_delimiter_arg(argv[i + 1], &csv_opts.delimiter)) {
                    fprintf(stderr, "tam-grid: %s requires a single-character delimiter\n",
                            arg);
                    td_cleanup_early(files, &opts, &clip, &cmdlog);
                    return 2;
                }
                i++;
                continue;
            }
            if (strncmp(arg, "--delimiter=", 12) == 0) {
                if (!td_parse_delimiter_arg(arg + 12, &csv_opts.delimiter)) {
                    fprintf(stderr, "tam-grid: invalid delimiter: %s\n",
                            arg + 12);
                    td_cleanup_early(files, &opts, &clip, &cmdlog);
                    return 2;
                }
                continue;
            }
            if (strncmp(arg, "-d", 2) == 0 && arg[2] != '\0') {
                if (!td_parse_delimiter_arg(arg + 2, &csv_opts.delimiter)) {
                    fprintf(stderr, "tam-grid: invalid delimiter: %s\n",
                            arg + 2);
                    td_cleanup_early(files, &opts, &clip, &cmdlog);
                    return 2;
                }
                continue;
            }
            fprintf(stderr, "tam-grid: unknown argument: %s\n", arg);
            td_usage(stderr);
            td_cleanup_early(files, &opts, &clip, &cmdlog);
            return 2;
        }
        files[nfiles++] = arg;
    }

    if (!td_options_load(&opts, config_path, err, sizeof(err))) {
        fprintf(stderr, "tam-grid: config warning: %s\n", err);
        err[0] = '\0';
    }
    if (csv_opts.delimiter == '\0' && opts.default_delimiter != '\0')
        csv_opts.delimiter = opts.default_delimiter;
    if (!opts.csv_has_header)
        csv_opts.has_header = false;

    if (ps_mode) {
        td_sheet_t *sheet = td_ps_load(err, sizeof(err));

        if (!sheet || !td_stack_push(&stack, sheet)) {
            fprintf(stderr, "tam-grid: %s\n",
                    err[0] ? err : "failed to load process table");
            td_sheet_free(sheet);
            td_stack_free(&stack);
            free(files);
            td_options_free(&opts);
            td_clipboard_free(&clip);
            td_cmdlog_free(&cmdlog);
            return 1;
        }
    }

    if (nfiles > 0) {
        for (size_t i = 0; i < nfiles; i++) {
            td_sheet_t *sheet;

            if (strcmp(files[i], "-") == 0) {
                sheet = td_csv_load_fd(STDIN_FILENO, "stdin", &csv_opts,
                                       err, sizeof(err));
            } else {
                sheet = td_load_path(files[i], &csv_opts, forced_fmt,
                                     err, sizeof(err));
            }
            if (!sheet || !td_stack_push(&stack, sheet)) {
                fprintf(stderr, "tam-grid: %s\n",
                        err[0] ? err : "failed to load input");
                td_sheet_free(sheet);
                td_stack_free(&stack);
                free(files);
                td_options_free(&opts);
                td_clipboard_free(&clip);
                td_cmdlog_free(&cmdlog);
                return 1;
            }
        }
    } else if (!ps_mode && !demo && !isatty(STDIN_FILENO)) {
        td_sheet_t *sheet = td_csv_load_fd(STDIN_FILENO, "stdin", &csv_opts,
                                           err, sizeof(err));

        if (!sheet || !td_stack_push(&stack, sheet)) {
            fprintf(stderr, "tam-grid: %s\n",
                    err[0] ? err : "failed to load stdin");
            td_sheet_free(sheet);
            free(files);
            td_options_free(&opts);
            td_clipboard_free(&clip);
            td_cmdlog_free(&cmdlog);
            return 1;
        }
    } else if (!ps_mode) {
        td_sheet_t *sheet = td_demo_sheet();

        if (!sheet || !td_stack_push(&stack, sheet)) {
            fprintf(stderr, "tam-grid: cannot create demo sheet\n");
            td_sheet_free(sheet);
            free(files);
            td_clipboard_free(&clip);
            td_cmdlog_free(&cmdlog);
            return 1;
        }
    }
    free(files);

    exec_ctx.stack = &stack;
    exec_ctx.clip = &clip;
    exec_ctx.cmdlog = opts.record_cmdlog ? &cmdlog : NULL;
    exec_ctx.opts = &opts;
    exec_ctx.csv_opts = &csv_opts;
    exec_ctx.term_rows = 24;
    exec_ctx.msg = msg;
    exec_ctx.msg_cap = sizeof(msg);
    exec_ctx.msg_err = &msg_err;
    exec_ctx.quit = &quit;

    if (play_path) {
        if (!td_cmdlog_replay_file(play_path, &stack, td_replay_exec_cb,
                                   &exec_ctx, &quit, err, sizeof(err))) {
            fprintf(stderr, "tam-grid: replay failed: %s\n",
                    err[0] ? err : "unknown error");
            td_stack_free(&stack);
            td_options_free(&opts);
            td_clipboard_free(&clip);
            td_cmdlog_free(&cmdlog);
            return 1;
        }
    }

    if (batch || quit || stack.len == 0) {
        td_stack_free(&stack);
        td_options_free(&opts);
        td_clipboard_free(&clip);
        td_cmdlog_free(&cmdlog);
        return 0;
    }

    rc = td_ui_run(&stack, &clip, opts.record_cmdlog ? &cmdlog : NULL, &opts,
                   &csv_opts);

    td_stack_free(&stack);
    td_options_free(&opts);
    td_clipboard_free(&clip);
    td_cmdlog_free(&cmdlog);
    return rc;
}

#endif /* TD_TAM_GRID_NO_MAIN */
