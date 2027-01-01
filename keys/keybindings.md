# tam-grid keybindings

`tam-grid` follows the
[Tamlinux keybinding standard](https://github.com/greenermoose/tam-idol/blob/dev/keys/keybindings.md).
One table in `src/binds.c` builds the keys, the footer hints, the menus,
the Guide (`g` / `Ctrl+G`), and `tam-grid --binds`.

## Navigation and paging

| Keys | Action |
| --- | --- |
| `Up`, `Down`, `Left`, `Right` / `k`, `j`, `h`, `l` | Move cursor one cell |
| `PageUp`, `b` / `PageDown`, `Space` | Scroll up / down one page |
| `Home`, `, h` / `End`, `, l` | First / last visible column |
| `, ,`, `, k` / `G`, `, j` | First / last row |
| `<`, `>` | Previous / next distinct value in column |
| `{`, `}` | Previous / next blank cell in column |

## Selection, search and sorting

| Keys | Action |
| --- | --- |
| `s`, `u`, `t` | Select, unselect, toggle current row |
| `, s`, `, u`, `, t` | Select, unselect, toggle all rows |
| `\|`, `\`, `, \|`, `, \` | Select / unselect rows by regex (column / all) |
| `Ctrl+F`, `/`, `?`, `, /`, `, ?` | Regex search (forward/backward, column/all) |
| `n`, `N` | Next / previous search match |
| `"` | Duplicate selected rows into a new sheet |
| `[`, `]`, `, [`, `, ]` | Sort ascending / descending (column / keys) |

## Editing, clipboard and undo

| Keys | Action |
| --- | --- |
| `e`, `, e` | Edit current cell / set selected cells in column |
| `z d`, `, z d` | Clear current cell / clear selected cells |
| `a`, `, a`, `z a` | Insert blank row / N blank rows / append column |
| `, "`, `z "` | Duplicate current row / column in place |
| `d`, `, d` | Delete current row / selected rows (yanks) |
| `y`, `, y`, `z y`, `, z y` | Yank row / selected rows / cell / selected cells |
| `p`, `P`, `z p` | Paste after / before / into current cell |
| `U`, `R` | Undo / redo last edit |

## Columns, expressions and analysis

| Keys | Action |
| --- | --- |
| `H`, `L` | Slide current column left / right |
| `-`, `, v` | Hide current column / unhide all columns |
| `!` | Pin or unpin current column as a key column |
| `_`, `, _`, `z _` | Autosize column / all columns / set width |
| `^` | Rename current column |
| `#`, `%`, `$`, `@`, `~`, `z ~` | Set column type (int, float, currency, date, str, any) |
| `=`, `, =` | Add computed expression column / set selected by expr |
| `:`, `;` | Split column by delimiter / regex capture groups |
| `F`, `, F`, `Enter` | Frequency table (col / keys) / dive into row |
| `+`, `z +` | Attach persistent / compute one-off aggregator |
| `I`, `W`, `M`, `&` | Describe / Pivot / Melt / Join top two sheets |
| `.`, `, .` | Scatter plot / bar chart (all numeric columns) |

## Metasheets, menus, prompts and Guide

| Keys | Action |
| --- | --- |
| `S`, `, S`, `C`, `, C`, `O`, `D` | Sheets / Columns / Options / Command Log sheets |
| `Ctrl+S` | Save sheet atomically (CSV, TSV, JSON, JSONL, `.vd`) |
| `Ctrl+E` | Open searchable Commands menu |
| `g`, `Ctrl+G` | Open Guide (search, keys, offline Guide page) |
| `Ctrl+L` | Redraw the screen |
| `Ctrl+P` | Pause (`fg` returns) |
| `Escape` | Close modal, cancel prompt, or clear prefix |
| `q` | Close current sheet (quits on last sheet) |
| `Ctrl+Q`, `, q` | Quit all sheets |

In a prompt, standard `libtam-tui` line editing applies: `Left`, `Right`,
`Home`, `End`, `Up`/`Down` (per-prompt history), `Ctrl+K` (kill to end),
`Ctrl+Backspace` / `Alt+Backspace` (delete word), `Enter` (accept), and
`Escape` (cancel).

In plot view, `Arrows` / `h j k l` pan, `+` / `=` zoom in, `-` zoom out,
and `0` / `r` reset the view.

## Mouse

- Left click a column header to move to that column (clicking the active
  header sorts ascending).
- Left click a cell to select it; clicking the active cell dives (`Enter`).
- Right click a cell to open the row/column context menu.
- Scroll wheel moves through rows (or zooms in plot view).
- Click footer hints (`g Guide`, `q Close sheet`, `Ctrl+E Commands`) or
  prompt/modal controls directly.

## Key migrations from 1.2.4 (D97)

- Page up: `PageUp` or `b` replaces `Ctrl+B`.
- Search and page down: `Ctrl+F` moves to forward search (`find`, alongside
  `/`), while `PageDown` or `Space` moves down one page.
- Commands: `Ctrl+E` replaces `Space` for the searchable Commands menu.
- Guide: `g` or `Ctrl+G` replaces `Backspace` and `Ctrl+H` (`guidance`).
- Prompts: `libtam-tui` prompt editing (`Ctrl+K`, `Ctrl+Backspace` /
  `Alt+Backspace`, `Home` / `End`) replaces `Ctrl+U` / `Ctrl+W` / `Ctrl+A`
  / `Ctrl+E`.

## Custom keys

Put user bindings in `$XDG_CONFIG_HOME/tamlinux/keys/tam-grid.keys` or
`~/.config/tamlinux/keys/tam-grid.keys` (for example `include standard`,
then `bind tam-grid.default F6 reload-keys`). Run `tam-keys reload tam-grid`
to reload a running session without restarting; bad files leave the active
bindings intact. `tam-grid --binds` prints all active bindings.
