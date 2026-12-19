---
description: Build every template under its target chip (mirrors build.yml)
---

Iterate through every template in `templates/` and try to build it against the
chip for its family. Mirrors the GitHub Actions matrix from
`.github/workflows/build.yml`.

Matrix:

- `STM32F407VG`: `blink`, `blink-rtos`, `unit-test-demo`
- `STM32G0B1CC`: `blink`

For each template name (the `[template].name` field in template.toml, not the
directory path), create and build a temporary project:

```bash
REPO_ROOT="$(pwd)"
CHIP=STM32F407VG
TEMPLATE=blink
rm -rf /tmp/ci-$TEMPLATE
( cd /tmp && STMSDK_PATH="$REPO_ROOT" stmtool project create "ci-$TEMPLATE" --chip "$CHIP" --template "$TEMPLATE" )
( cd "/tmp/ci-$TEMPLATE" && STMSDK_PATH="$REPO_ROOT" stmtool build )
```

Continue past failures so you can report the full pass/fail matrix.
At the end, print a table of `<template> (<chip>): OK / FAIL`.

If any template fails, surface the exact compiler error -- do NOT
disable warning flags or add `-Wno-*` to make the failure disappear
(see CLAUDE.md). Fix the source, or ask the user.
