# P09: Shared `libtam-tui` terminal interface

- **Status:** done (2027-01-01; landed in 1.3.0)
- **Versions:** 1.3.0

## Goal

Move `tam-grid` onto `libtam`'s shared terminal interface (`libtam-tui >= 0.64.1`), removing its private terminal engine, key decoder, prefix machine, and prompt editor while satisfying K95, K96, K107, and K117.

## Versions

- **1.3.0 (done 2027-01-01, NB48):**
  - Replace `src/term.{h,c}` and `src/input.{h,c}` with `src/binds.{h,c}` and `src/ui.{h,c}` backed by `tam_tui_open`, `tam_tui_actions`, `tam_tui_prompt`, `tam_tui_confirm`, `tam_tui_menu`, `tam_tui_help` (Guide), and `tam_tty_read`.
  - Conform keys to the `tam-idol` standard (`Ctrl+B` -> `PageUp`/`b`, `Ctrl+F` -> `find`, `Space` -> `page-down`, `Ctrl+E` -> `execute` Commands, `g`/`Ctrl+G` -> `guidance` Guide, `Ctrl+Q` -> `quit`, `Ctrl+P` -> `pause`, `Ctrl+L` -> `clear-screen`, keeping `Home`/`End` as first/last column).
  - Add `--binds`, shared user keyfiles (`tam-grid.keys`), live key reload (`tam-keys reload tam-grid`), and pointer support (header click/sort, cell select/dive, right-click context menu, wheel scroll, clickable footer hints).

## Acceptance

- `make test` (ASan/UBSan unit, keyboard/mouse UI, and PTY tests across `xterm-256color`, `TERM=linux`, `NO_COLOR`, and `LC_ALL=C`) and `make smoke` pass.
- `tam-idol/tools/check-keys.lua .`, `tam-grid --binds | tam-idol/tools/check-keys.lua --binds tam-grid`, `tam-idol/tools/idol-check .`, and `tamlinux/tools/check-prefixes.lua --only tam-grid` pass.

## Dependencies

`libtam` (`libtam-tui`, `libtam-actions`, `libtam-keymap`, `libtam`) >= 0.64.1 and libc.

## Risks

- Two-step `,`/`z` sequences are handled natively by `tam_tui_actions_press`; the two 3-step `,zd`/`,zy` sequences route through a dedicated `comma-z` view.
