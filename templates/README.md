# Sprint templates

Starting points for common programs. Each file runs as-is (`build/sprint run templates/NAME.sp`),
is deterministic, and is checked by `make test` against `tests/templates/NAME.out`.
Copy one, rename it, and replace the marked `TODO` parts.

| file | use case |
|------|----------|
| `cli_tool.sp` | command-line program: `sys.args`, flags, usage, exit status |
| `library_module.sp` | a module with exported API and a self-check section |
| `test_file.sp` | tiny test harness with `assert` and a pass/fail summary |
| `algorithm.sp` | algorithm skeleton: pure function, edge cases, checks |
| `data_pipeline.sp` | `|>` pipelines, destructuring defaults, `match` |
| `class_model.sp` | classes: construction, methods, inheritance |
| `state_machine.sp` | `match`-driven state machine |
| `error_handling.sp` | `throw` / `try` / `catch` / `defer` patterns |
| `text_report.sp` | regex, templates and word wrapping into a report |
| `numeric_report.sp` | statistics, linear algebra and FFT |
