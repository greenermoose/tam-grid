#include "test.h"

#include "binds.h"
#include "csv.h"
#include "sheet.h"
#include "tam-grid.h"
#include "ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <tam_tui.h>
#include <unistd.h>

#define UI_ROWS 30
#define UI_COLS 120

static void row_text(tam_tui_t *tui, int row, char *out, size_t cap)
{
    size_t len = 0;
    tam_tui_cell_t cell;

    out[0] = '\0';
    for (int col = 0; tam_tui_cell(tui, row, col, &cell) && len + 1 < cap; col++)
        len += (size_t)snprintf(out + len, cap - len, "%s", cell.text);
}

static int col_of(tam_tui_t *tui, int row, const char *want)
{
    tam_tui_cell_t cell;

    for (int col = 0; tam_tui_cell(tui, row, col, &cell); col++) {
        size_t n = 0;

        for (int c = col; want[n] && tam_tui_cell(tui, row, c, &cell); c++) {
            size_t len = strlen(cell.text);

            if (len == 0 || strncmp(want + n, cell.text, len) != 0)
                break;
            n += len;
        }
        if (!want[n])
            return col;
    }
    return -1;
}

static int row_of(tam_tui_t *tui, const char *want)
{
    tam_tui_rect_t sc = tam_tui_screen(tui);

    for (int r = 0; r < sc.rows; r++) {
        if (col_of(tui, r, want) >= 0)
            return r;
    }
    return -1;
}

static bool shown(tam_tui_t *tui, const char *want)
{
    return row_of(tui, want) >= 0;
}

static void send_keys(td_ui_t *ui, const char *seq)
{
    size_t n = strlen(seq);
    size_t off = 0;
    tam_tui_event_t ev;

    while (off < n && ui->running) {
        int took = tam_tui_feed(ui->tui, seq + off, n - off);

        TD_CHECK(took > 0);
        if (took <= 0)
            break;
        off += (size_t)took;
        while (tam_tui_next(ui->tui, &ev) == 1) {
            td_ui_event(ui, &ev);
            if (!ui->running)
                break;
        }
    }
    while (ui->running && tam_tui_waiting(ui->tui) &&
           tam_tui_timeout(ui->tui, &ev) == 1) {
        td_ui_event(ui, &ev);
    }
    if (ui->running)
        TD_CHECK_INT(td_ui_draw(ui), 0);
}

static void send_click(td_ui_t *ui, int btn, int row0, int col0)
{
    char seq[64];

    snprintf(seq, sizeof(seq), "\033[<%d;%d;%dM\033[<%d;%d;%dm",
             btn, col0 + 1, row0 + 1, btn, col0 + 1, row0 + 1);
    send_keys(ui, seq);
}

static void send_wheel(td_ui_t *ui, bool down, int row0, int col0)
{
    char seq[64];

    snprintf(seq, sizeof(seq), "\033[<%d;%d;%dM",
             down ? 65 : 64, col0 + 1, row0 + 1);
    send_keys(ui, seq);
}

static void test_keyboard_workflows(void)
{
    td_stack_t stack = { 0 };
    td_clipboard_t clip;
    td_cmdlog_t cmdlog;
    td_options_t opts;
    td_csv_opts_t csv_opts;
    td_sheet_t *demo = td_demo_sheet();
    tam_tui_t *tui;
    tam_tui_actions_t *actions;
    td_ui_t ui;
    char err[160] = "";

    TD_CHECK(demo != NULL);
    TD_CHECK(td_stack_push(&stack, demo));
    td_clipboard_init(&clip);
    td_cmdlog_init(&cmdlog);
    td_options_init(&opts);
    opts.record_cmdlog = true;
    td_csv_opts_default(&csv_opts);

    tui = tam_tui_open(&(tam_tui_options_t){
        .rows = UI_ROWS, .cols = UI_COLS,
        .colors = TAM_TUI_COLORS_256,
        .chars = TAM_TUI_CHARS_UNICODE,
        .editor_input = true,
    });
    TD_CHECK(tui != NULL);
    actions = td_actions_new(false, err, sizeof(err));
    TD_CHECK(actions != NULL);

    td_ui_init(&ui, tui, NULL, actions, &stack, &clip, &cmdlog, &opts,
               &csv_opts, true);
    TD_CHECK_INT(td_ui_draw(&ui), 0);
    TD_CHECK(shown(tui, "tam-grid"));
    TD_CHECK(shown(tui, "Alice"));
    TD_CHECK(shown(tui, "g Guide"));
    TD_CHECK(shown(tui, "Ctrl+E Commands"));

    /* Navigation: j/k/l/h, End/Home, G/,, , Space/b */
    send_keys(&ui, "j");
    TD_CHECK_INT(demo->cursor_row, 1);
    send_keys(&ui, "k");
    TD_CHECK_INT(demo->cursor_row, 0);
    send_keys(&ui, "l");
    TD_CHECK_INT(demo->cursor_col, 1);
    send_keys(&ui, "\033[F"); /* End -> last col */
    TD_CHECK_INT(demo->cursor_col, 5);
    send_keys(&ui, "\033[H"); /* Home -> first col */
    TD_CHECK_INT(demo->cursor_col, 0);
    send_keys(&ui, "G");
    TD_CHECK_INT(demo->cursor_row, 7);
    send_keys(&ui, ",,");
    TD_CHECK_INT(demo->cursor_row, 0);
    send_keys(&ui, " ");
    TD_CHECK(demo->cursor_row > 0);
    send_keys(&ui, "b");
    TD_CHECK_INT(demo->cursor_row, 0);

    /* Selection + dup-selected + pop sheet */
    send_keys(&ui, "s");
    TD_CHECK_INT(demo->nselected, 1);
    send_keys(&ui, "\"");
    TD_CHECK_INT(stack.len, 2);
    TD_CHECK_INT(td_stack_active(&stack)->nrows, 1);
    send_keys(&ui, "q");
    TD_CHECK_INT(stack.len, 1);

    /* Search via Ctrl+F + prompt history */
    send_keys(&ui, "\006Carol\r");
    TD_CHECK_INT(demo->cursor_row, 2);
    send_keys(&ui, "\006\033[A\r"); /* Ctrl+F, Up history ("Carol"), Enter */
    TD_CHECK_INT(demo->cursor_row, 2);

    /* Edit cell, Undo, Redo */
    send_keys(&ui, "e\033[H\013Carolyn\r"); /* e, Home, Ctrl+K, type, Enter */
    TD_CHECK(shown(tui, "Carolyn"));
    send_keys(&ui, "U");
    TD_CHECK(shown(tui, "Carol"));
    send_keys(&ui, "R");
    TD_CHECK(shown(tui, "Carolyn"));

    /* 3-key ,zd and ,zy via comma-z view */
    send_keys(&ui, ",,");
    send_keys(&ui, ",s"); /* select all */
    TD_CHECK_INT(demo->nselected, 8);
    send_keys(&ui, ",zy");
    TD_CHECK(shown(tui, "yanked 8 cells"));
    send_keys(&ui, ",zd");
    TD_CHECK(shown(tui, "cleared 8 selected cells"));
    send_keys(&ui, "U");
    send_keys(&ui, ",u");
    TD_CHECK_INT(demo->nselected, 0);

    /* Prefix ,z + Escape cancels cleanly */
    send_keys(&ui, ",z\033");
    TD_CHECK(!ui.comma_z);

    /* Aggregator + Frequency + Dive + Describe + Pivot + Expr */
    send_keys(&ui, "l"); /* qty col */
    send_keys(&ui, "+sum\r");
    TD_CHECK(shown(tui, "sum="));
    send_keys(&ui, "F");
    TD_CHECK_INT(stack.len, 2);
    send_keys(&ui, "\r"); /* dive */
    TD_CHECK_INT(stack.len, 3);
    send_keys(&ui, "qq");
    TD_CHECK_INT(stack.len, 1);

    send_keys(&ui, "I");
    TD_CHECK_INT(td_stack_active(&stack)->kind, TD_SHEET_DESCRIBE);
    send_keys(&ui, "q");

    send_keys(&ui, "=qty * 2\r");
    TD_CHECK_INT(demo->ncols, 7);

    /* Metasheets: S, C, O, D and Plot . */
    send_keys(&ui, "S");
    TD_CHECK_INT(td_stack_active(&stack)->kind, TD_SHEET_SHEETS);
    send_keys(&ui, "q");
    send_keys(&ui, "C");
    TD_CHECK_INT(td_stack_active(&stack)->kind, TD_SHEET_COLS);
    send_keys(&ui, "q");
    send_keys(&ui, "D");
    TD_CHECK(strcmp(td_stack_active(&stack)->name, "cmdlog") == 0);
    send_keys(&ui, "q");

    send_keys(&ui, ".");
    TD_CHECK_INT(td_stack_active(&stack)->kind, TD_SHEET_PLOT);
    send_keys(&ui, "+0q");
    TD_CHECK_INT(stack.len, 1);

    /* Save via Ctrl+S prompt */
    char save_path[] = "/tmp/td_ui_save_XXXXXX";
    int fd = mkstemp(save_path);
    TD_CHECK(fd >= 0);
    if (fd >= 0)
        close(fd);
    char save_seq[128];
    snprintf(save_seq, sizeof(save_seq), "\023\033[H\013%s\r", save_path);
    send_keys(&ui, save_seq);
    TD_CHECK(shown(tui, "saved 8 rows"));
    unlink(save_path);

    /* Guide modal: g opens, / searches, Escape closes without quitting */
    send_keys(&ui, "g");
    TD_CHECK_INT(tam_tui_modal(tui), TAM_TUI_MODAL_HELP);
    TD_CHECK(shown(tui, "Guide"));
    send_keys(&ui, "\033");
    TD_CHECK_INT(tam_tui_modal(tui), TAM_TUI_MODAL_NONE);
    TD_CHECK(ui.running);

    /* Commands menu: Ctrl+E opens, narrow "Describe", Enter runs it */
    send_keys(&ui, "\005Describe\r");
    TD_CHECK_INT(td_stack_active(&stack)->kind, TD_SHEET_DESCRIBE);
    send_keys(&ui, "q");

    /* confirm_quit modal: No cancels, Yes quits */
    opts.confirm_quit = true;
    send_keys(&ui, "\021"); /* Ctrl+Q */
    TD_CHECK_INT(tam_tui_modal(tui), TAM_TUI_MODAL_CONFIRM);
    send_keys(&ui, "n");
    TD_CHECK(ui.running);
    TD_CHECK(shown(tui, "quit cancelled"));

    send_keys(&ui, "\021"); /* Ctrl+Q */
    TD_CHECK_INT(tam_tui_modal(tui), TAM_TUI_MODAL_CONFIRM);
    send_keys(&ui, "y");
    TD_CHECK(!ui.running);

    td_ui_free(&ui);
    tam_tui_close(tui);
    tam_tui_actions_free(actions);
    td_stack_free(&stack);
    td_clipboard_free(&clip);
    td_cmdlog_free(&cmdlog);
    td_options_free(&opts);
}

static void test_mouse_and_sizes(void)
{
    td_stack_t stack = { 0 };
    td_clipboard_t clip;
    td_cmdlog_t cmdlog;
    td_options_t opts;
    td_csv_opts_t csv_opts;
    td_sheet_t *demo = td_demo_sheet();
    tam_tui_t *tui;
    tam_tui_actions_t *actions;
    td_ui_t ui;
    char err[160] = "";

    TD_CHECK(td_stack_push(&stack, demo));
    td_clipboard_init(&clip);
    td_cmdlog_init(&cmdlog);
    td_options_init(&opts);
    td_csv_opts_default(&csv_opts);

    tui = tam_tui_open(&(tam_tui_options_t){
        .rows = UI_ROWS, .cols = UI_COLS,
        .colors = TAM_TUI_COLORS_256,
        .chars = TAM_TUI_CHARS_UNICODE,
        .editor_input = true,
    });
    TD_CHECK(tui != NULL);
    actions = td_actions_new(false, err, sizeof(err));
    TD_CHECK(actions != NULL);
    td_ui_init(&ui, tui, NULL, actions, &stack, &clip, &cmdlog, &opts,
               &csv_opts, true);
    TD_CHECK_INT(td_ui_draw(&ui), 0);

    /* Click column header "qty" -> moves cursor_col to 1 */
    int hdr_row = row_of(tui, "qty");
    int qty_col = col_of(tui, hdr_row, "qty");
    TD_CHECK(hdr_row == 1 && qty_col >= 0);
    send_click(&ui, 0, hdr_row, qty_col);
    TD_CHECK_INT(demo->cursor_col, 1);

    /* Click active header "qty" again -> sorts ascending */
    send_click(&ui, 0, hdr_row, qty_col);
    TD_CHECK(shown(tui, "sorted ascending by qty"));

    /* Click cell on row 3 -> moves cursor_row to 2 */
    int eve_row = row_of(tui, "Eve");
    TD_CHECK(eve_row >= 2);
    send_click(&ui, 0, eve_row, 1);
    TD_CHECK_INT(demo->cursor_row, (size_t)(eve_row - ui.body_start_row));
    TD_CHECK_INT(demo->cursor_col, 0);

    /* Right-click cell opens context menu; click "Select current row" */
    send_click(&ui, 2, eve_row, 1);
    TD_CHECK_INT(tam_tui_modal(tui), TAM_TUI_MODAL_MENU);
    int sel_row = row_of(tui, "Select current row");
    int sel_col = col_of(tui, sel_row, "Select current row");
    TD_CHECK(sel_row >= 0 && sel_col >= 0);
    send_click(&ui, 0, sel_row, sel_col);
    TD_CHECK_INT(tam_tui_modal(tui), TAM_TUI_MODAL_NONE);
    TD_CHECK_INT(demo->nselected, 1);

    /* Open Frequency sheet: click cell (0,0) to select, click again to dive */
    send_keys(&ui, "F");
    TD_CHECK_INT(stack.len, 2);
    send_click(&ui, 0, 2, 1);
    send_click(&ui, 0, 2, 1);
    TD_CHECK_INT(stack.len, 3);
    send_keys(&ui, "qq");
    TD_CHECK_INT(stack.len, 1);

    /* Wheel down and up */
    demo->cursor_row = 0;
    send_wheel(&ui, true, 3, 2);
    TD_CHECK_INT(demo->cursor_row, 3);
    send_wheel(&ui, false, 3, 2);
    TD_CHECK_INT(demo->cursor_row, 0);

    /* Click status hint "g Guide", then click Close X in Guide */
    int status_row = UI_ROWS - 1;
    int guide_col = col_of(tui, status_row, "Guide");
    TD_CHECK(guide_col >= 0);
    send_click(&ui, 0, status_row, guide_col);
    TD_CHECK_INT(tam_tui_modal(tui), TAM_TUI_MODAL_HELP);
    int x_row = row_of(tui, "X");
    int x_col = (x_row >= 0) ? col_of(tui, x_row, "X") : -1;
    if (x_row >= 0 && x_col >= 0) {
        send_click(&ui, 0, x_row, x_col);
        TD_CHECK_INT(tam_tui_modal(tui), TAM_TUI_MODAL_NONE);
    } else {
        send_keys(&ui, "\033");
    }

    /* Click status hint "Ctrl+E Commands", then Escape */
    int cmd_col = col_of(tui, status_row, "Commands");
    TD_CHECK(cmd_col >= 0);
    send_click(&ui, 0, status_row, cmd_col);
    TD_CHECK_INT(tam_tui_modal(tui), TAM_TUI_MODAL_MENU);
    send_keys(&ui, "\033");

    /* Resize small (40x12) and too-small (19x4) */
    TD_CHECK_INT(tam_tui_resize(tui, 12, 40), 0);
    TD_CHECK_INT(td_ui_draw(&ui), 0);
    TD_CHECK(shown(tui, "tam-grid"));
    TD_CHECK_INT(tam_tui_resize(tui, 4, 19), 0);
    TD_CHECK(tam_tui_too_small(tui));
    TD_CHECK_INT(td_ui_draw(&ui), 0);
    TD_CHECK_INT(tam_tui_resize(tui, UI_ROWS, UI_COLS), 0);
    TD_CHECK_INT(td_ui_draw(&ui), 0);

    /* Click status hint "q Close sheet" -> quits */
    int quit_col = col_of(tui, status_row, "Close sheet");
    TD_CHECK(quit_col >= 0);
    send_click(&ui, 0, status_row, quit_col);
    TD_CHECK(!ui.running);

    td_ui_free(&ui);
    tam_tui_close(tui);
    tam_tui_actions_free(actions);
    td_stack_free(&stack);
    td_clipboard_free(&clip);
    td_cmdlog_free(&cmdlog);
    td_options_free(&opts);
}

static void test_color_sets(void)
{
    static const tam_tui_colors_t sets[3] = {
        TAM_TUI_COLORS_256, TAM_TUI_COLORS_8, TAM_TUI_COLORS_NONE
    };
    static const tam_tui_chars_t chars[2] = {
        TAM_TUI_CHARS_UNICODE, TAM_TUI_CHARS_ASCII
    };

    for (size_t s = 0; s < 3; s++) {
        for (size_t c = 0; c < 2; c++) {
            td_stack_t stack = { 0 };
            td_clipboard_t clip;
            td_cmdlog_t cmdlog;
            td_options_t opts;
            td_csv_opts_t csv_opts;
            td_sheet_t *demo = td_demo_sheet();
            char err[160] = "";

            TD_CHECK(td_stack_push(&stack, demo));
            td_sheet_select_row(demo, 0);
            td_clipboard_init(&clip);
            td_cmdlog_init(&cmdlog);
            td_options_init(&opts);
            td_csv_opts_default(&csv_opts);

            tam_tui_t *tui = tam_tui_open(&(tam_tui_options_t){
                .rows = 24, .cols = 80,
                .colors = sets[s],
                .chars = chars[c],
                .editor_input = true,
            });
            tam_tui_actions_t *actions = td_actions_new(false, err, sizeof(err));
            td_ui_t ui;
            char line[320];

            TD_CHECK(tui && actions);
            td_ui_init(&ui, tui, NULL, actions, &stack, &clip, &cmdlog, &opts,
                       &csv_opts, chars[c] == TAM_TUI_CHARS_UNICODE);
            TD_CHECK_INT(td_ui_draw(&ui), 0);
            row_text(tui, 1, line, sizeof(line));
            if (chars[c] == TAM_TUI_CHARS_ASCII) {
                TD_CHECK(strchr(line, '|') != NULL);
                TD_CHECK(strstr(line, "\xe2\x94\x82") == NULL);
            } else {
                TD_CHECK(strstr(line, "\xe2\x95\x91") != NULL);
            }

            td_ui_free(&ui);
            tam_tui_close(tui);
            tam_tui_actions_free(actions);
            td_stack_free(&stack);
            td_clipboard_free(&clip);
            td_cmdlog_free(&cmdlog);
            td_options_free(&opts);
        }
    }
}

void test_ui(void)
{
    test_keyboard_workflows();
    test_mouse_and_sizes();
    test_color_sets();
}
