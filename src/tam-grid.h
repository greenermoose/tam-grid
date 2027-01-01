#ifndef TD_TAM_GRID_H
#define TD_TAM_GRID_H

#include <stdbool.h>
#include <stddef.h>

#include "clipboard.h"
#include "cmdlog.h"
#include "csv.h"
#include "options.h"
#include "sheet.h"

typedef struct {
    td_stack_t *stack;
    td_clipboard_t *clip;
    td_cmdlog_t *cmdlog;
    td_options_t *opts;
    const td_csv_opts_t *csv_opts;
    int term_rows;
    char *msg;
    size_t msg_cap;
    bool *msg_err;
    bool *quit;
} td_exec_ctx_t;

td_sheet_t *td_demo_sheet(void);
bool td_exec_action(td_cmd_t cmd, const char *input_arg, td_exec_ctx_t *ctx,
                    char *err, size_t err_cap);

#endif /* TD_TAM_GRID_H */
