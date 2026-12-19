---
description: Build a single template under its target chip
argument-hint: <template-name> (e.g. blink, blink-rtos, unit-test-demo)
---

Generate and build one specific template against its target chip. Use
the argument supplied as the template name from `[template].name`
in template.toml (e.g. `blink`, `blink-rtos`, `unit-test-demo`).
Use `STM32G0B1CC` for G0 templates (`g0/blink`) and `STM32F407VG` for F4.

```bash
TEMPLATE=blink
CHIP=STM32F407VG
REPO_ROOT="$(pwd)"
rm -rf /tmp/test-$TEMPLATE
( cd /tmp && STMSDK_PATH="$REPO_ROOT" stmtool project create "test-$TEMPLATE" --chip "$CHIP" --template "$TEMPLATE" )
cd "/tmp/test-$TEMPLATE"
STMSDK_PATH="$REPO_ROOT" stmtool build
```

Report whether the build succeeded and the final flash/RAM size from
`arm-none-eabi-size`. On failure, surface the first compiler error.
Do not suppress warnings to force a green build (see CLAUDE.md
quality-enforcement rule).
