# Agent Instructions

## Sub-agent reasoning limit

- Every spawned sub-agent must use a reasoning level of `high` or lower.
- Never spawn or configure a sub-agent with a reasoning level above `high`.
- This limit also applies to nested sub-agents spawned by another sub-agent.

## Testing scope

- Do not run tests by default.
- Run tests only when they are critical to validating the requested fix or feature.
- When tests are critical, run only focused tests that directly cover the changed fix or feature.
- Do not run full test suites, broad test commands, or unrelated tests.
