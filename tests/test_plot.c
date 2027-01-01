#include "test.h"

#include <tam_tui.h>

#include "csv.h"
#include "plot.h"
#include "ui.h"

void test_plot(void)
{
    static const char data[] = "x,y,z\n1,10,5\n2,20,15\n3,30,25\n";
    char err[128] = "";
    td_csv_opts_t opts;
    td_sheet_t *src;
    td_sheet_t *plot;
    tam_tui_t *tui;
    tam_tui_rect_t body;
    tam_tui_cell_t cell;
    bool found_braille = false;
    bool found_ascii = false;

    td_csv_opts_default(&opts);
    src = td_csv_load_mem("nums", NULL, data, sizeof(data) - 1, &opts,
                          err, sizeof(err));
    TD_CHECK(src != NULL);
    src->cols[0].is_key = true;
    src->cursor_col = 1;

    plot = td_plot_sheet_build(src, false, err, sizeof(err));
    TD_CHECK(plot != NULL);
    TD_CHECK_INT(plot->kind, TD_SHEET_PLOT);

    /* UTF-8 Braille rendering through libtam-tui */
    tui = tam_tui_open(&(tam_tui_options_t){
        .rows = 20, .cols = 60,
        .colors = TAM_TUI_COLORS_256,
        .chars = TAM_TUI_CHARS_UNICODE,
    });
    TD_CHECK(tui != NULL);
    td_ui_styles(tui);
    tam_tui_frame_begin(tui);
    body = tam_tui_body(tui);
    td_plot_render(tui, body, plot, true, true);
    (void)tam_tui_frame_end(tui);
    for (int r = body.row + 1; r < body.row + body.rows - 1 && !found_braille; r++) {
        for (int c = 11; c < 59; c++) {
            if (tam_tui_cell(tui, r, c, &cell) &&
                ((unsigned char)cell.text[0] == 0xE2 &&
                 (unsigned char)cell.text[1] >= 0xA0 &&
                 (unsigned char)cell.text[1] <= 0xA3)) {
                found_braille = true;
                break;
            }
        }
    }
    TD_CHECK(found_braille);
    tam_tui_close(tui);

    /* ASCII fallback rendering on non-UTF-8 Linux VT */
    tui = tam_tui_open(&(tam_tui_options_t){
        .rows = 20, .cols = 60,
        .colors = TAM_TUI_COLORS_8,
        .chars = TAM_TUI_CHARS_ASCII,
    });
    TD_CHECK(tui != NULL);
    td_ui_styles(tui);
    tam_tui_frame_begin(tui);
    body = tam_tui_body(tui);
    td_plot_render(tui, body, plot, true, false);
    (void)tam_tui_frame_end(tui);
    for (int r = body.row + 1; r < body.row + body.rows - 1 && !found_ascii; r++) {
        for (int c = 11; c < 59; c++) {
            if (tam_tui_cell(tui, r, c, &cell) &&
                (cell.text[0] == '.' || cell.text[0] == ':' ||
                 cell.text[0] == '*' || cell.text[0] == '#')) {
                found_ascii = true;
                break;
            }
        }
    }
    TD_CHECK(found_ascii);
    tam_tui_close(tui);

    td_plot_pan_zoom(plot, 1, 0, 0.5, false);
    td_plot_pan_zoom(plot, 0, 0, 1.0, true);
    td_sheet_free(plot);

    /* Multi-series plot (,.) */
    plot = td_plot_sheet_build(src, true, err, sizeof(err));
    TD_CHECK(plot != NULL);
    TD_CHECK_INT(((td_plot_meta_t *)plot->meta)->nseries, 2);
    td_sheet_free(plot);

    td_sheet_free(src);
}
