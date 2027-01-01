#ifndef TD_BINDS_H
#define TD_BINDS_H

#include "cmdlog.h"
#include <tam_tui.h>
#include <stdio.h>

#define TD_VIEW_SHEET   "default"
#define TD_VIEW_COMMA_Z "comma-z"
#define TD_VIEW_PLOT    "plot"

tam_tui_actions_t *td_actions_new(bool user, char *err, size_t cap);
int td_binds_print(const tam_tui_actions_t *actions, FILE *out);
td_cmd_t td_action_to_cmd(const char *id);

#endif /* TD_BINDS_H */
