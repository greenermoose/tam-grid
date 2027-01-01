# tam-grid roadmap

`tam-grid` is Tamlinux's pure-C17, zero-Python tabular data explorer and
editor inspired by VisiData, built on `libtam`.

- **Current version:** `1.3.0` (branch `dev`)
- **Progress:** 9 of 9 phases done (PH01–PH09)
- **Versioning:** Semantic versioning; pre-1.0 minor versions marked
  phases through `1.0.0`, post-1.0 patches fix defects/hotspots and minor
  versions add capabilities or structural performance improvements.

## Phase summary

| Phase | Versions | Goal | Plan | Status |
| --- | --- | --- | --- | --- |
| **PH01** | 0.1.0 | Foundation, build/sanitizers, VT terminal engine, core data model, demo shell | [P08-workplan.md](plans/P08-workplan.md) | Done (2026-11-13) |
| **PH02** | 0.2.0 | Native CSV/TSV parser, viewport rendering, grid navigation, atomic saver (MVP) | [P01-workplan.md](plans/P01-workplan.md) | Done (2026-11-13) |
| **PH03** | 0.3.0 | Row selection bitset, regex search, filtering, and typed multi-column sorting | [P02-workplan.md](plans/P02-workplan.md) | Done (2026-11-13) |
| **PH04** | 0.4.0 | In-place editing, clipboard/yank ring, undo/redo, and command replay log | [P03-editing-and-cmdlog.md](plans/P03-editing-and-cmdlog.md) | Done (2026-11-13) |
| **PH05** | 0.5.0 | Frequency tables, aggregation summaries, Describe sheet, pivot/melt, joins | [P04-analytics-and-joins.md](plans/P04-analytics-and-joins.md) | Done (2026-11-13) |
| **PH06** | 0.6.0 | Embedded C expression engine (`td_expr`) and derived/split columns | [P05-expressions.md](plans/P05-expressions.md) | Done (2026-11-13) |
| **PH07** | 1.0.0 | Metasheets, command palette/help, terminal plotting, extended format loaders | [P06-metasheets-and-v1.md](plans/P06-metasheets-and-v1.md) | Done (2026-11-13) |
| **PH08** | 1.0.1–1.2.0 | Benchmark harness, `libtam` safety fixes, and large-file performance optimization | [P07-performance-and-libtam.md](plans/P07-performance-and-libtam.md) | Done (2026-11-30) |
| **PH09** | 1.3.0 | Shared `libtam-tui` terminal interface, keybinding conformance, mouse, and `--binds` | [P09-shared-tui.md](plans/P09-shared-tui.md) | Done (2027-01-01) |

## Phases and milestones

### Phase PH01: Foundation and terminal engine (0.1.0) — [P08-workplan.md](plans/P08-workplan.md)

| Version | Milestone | Status |
| --- | --- | --- |
| **0.1.0** | Build/sanitizer harness, double-buffered VT terminal engine (`td_term`), core `td_sheet`/`td_val` model, demo shell | Done (2026-11-13) |

### Phase PH02: CSV/TSV loaders and grid navigation (0.2.0) — [P01-workplan.md](plans/P01-workplan.md)

| Version | Milestone | Status |
| --- | --- | --- |
| **0.2.0** | Streaming/`mmap` CSV/TSV parser (file and `stdin`), viewport & status bar, navigation/column controls, atomic saver | Done (2026-11-13) |

### Phase PH03: Selection, search, filtering, and sorting (0.3.0) — [P02-workplan.md](plans/P02-workplan.md)

| Version | Milestone | Status |
| --- | --- | --- |
| **0.3.0** | Row selection bitset, POSIX regex search, filtered sheet extraction, typed single/multi-column sorting | Done (2026-11-13) |

### Phase PH04: Editing, clipboard, undo/redo, and command log (0.4.0) — [P03-editing-and-cmdlog.md](plans/P03-editing-and-cmdlog.md)

| Version | Milestone | Status |
| --- | --- | --- |
| **0.4.0** | In-place cell/bulk editing, cross-sheet yank ring, per-sheet undo/redo, command log (`D`) with CLI replay (`-p`/`-b`) | Done (2026-11-13) |

### Phase PH05: Aggregation, frequency tables, pivot, and joins (0.5.0) — [P04-analytics-and-joins.md](plans/P04-analytics-and-joins.md)

| Version | Milestone | Status |
| --- | --- | --- |
| **0.5.0** | Frequency tables (`F`/`gF`), column aggregators (`+`/`z+`), Describe (`I`), pivot (`W`), melt (`M`), joins (`&`) | Done (2026-11-13) |

### Phase PH06: Native C expression engine (0.6.0) — [P05-expressions.md](plans/P05-expressions.md)

| Version | Milestone | Status |
| --- | --- | --- |
| **0.6.0** | Embedded C AST expression evaluator (`td_expr`), computed columns (`=`/`g=`), delimiter/regex column split (`:`/`;`) | Done (2026-11-13) |

### Phase PH07: Metasheets, plotting, and v1.0.0 (1.0.0) — [P06-metasheets-and-v1.md](plans/P06-metasheets-and-v1.md)

| Version | Milestone | Status |
| --- | --- | --- |
| **1.0.0** | Metasheets (`S`/`C`/`O`/Dir), command palette/help (`Space`/`Ctrl+H`), Braille/ASCII plots, JSON/JSONL/INI/FWF/`--ps` | Done (2026-11-13) |

### Phase PH08: Performance and libtam hardening (1.0.1–1.2.0) — [P07-performance-and-libtam.md](plans/P07-performance-and-libtam.md)

| Version | Milestone | Status |
| --- | --- | --- |
| **1.0.1** | Benchmark harness (`make bench`, `docs/BENCHMARKS.md`) | Done (harness; load/agg work moved to 1.1.0) |
| **1.0.2** | `libtam` 0.10.0: preserve permissions and write through symlinks on save; refuse FIFOs on load | Done (2026-11-26) |
| **1.0.3** | `libtam` shared-code fixes: `SIGHUP` exits cleanly, JSON/INI/FWF load from pipes, `tam_write_all` output loop | Done (2026-11-26) |
| **1.0.4** | Build and test against `libtam` 0.20.7 floor | Done |
| **1.0.5** | Parse numbers via `tam_parse` (libtam P04) | Done |
| **1.0.6** | Rename command and repository from `tam-data` to `tam-grid` | Done (2026-11-30) |
| **1.1.0** | Streaming JSONL, single-pass `describe`, CSV pre-sizing with `madvise` | Done (2026-11-30) |
| **1.2.0** | String sort key caching, compact `td_val_t`, further JSONL/describe tuning, cold-start | Done (2026-11-30) |

### Phase PH09: Shared terminal interface (1.3.0) — [P09-shared-tui.md](plans/P09-shared-tui.md)

| Version | Milestone | Status |
| --- | --- | --- |
| **1.3.0** | Port onto `libtam-tui`, remove private `td_term`/`td_input`/`td_prompt`, conform keys to `tam-idol`, add mouse and `--binds` | Done (2027-01-01) |

## How a milestone is done

A milestone is done when its acceptance checks in the phase plan pass
(`make test`, `make smoke`, and `make bench` where applicable) and Fred
has tried the build. Bump `VERSION`, update the phase plan, and update
this roadmap in the same change.
