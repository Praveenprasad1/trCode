# Straightline Systems C++

This codebase follows a practical, direct style focused on readable control flow, small helpers, and explicit validation. The goal is to keep parsing, networking, and rendering logic easy to trace from top to bottom.

## Core Ideas

- Prefer straight, top-down control flow over abstraction-heavy designs.
- Keep each function focused on one job.
- Validate input early and skip malformed data safely.
- Use the C++ standard library first, and drop to low-level system or TLS APIs only where needed.
- Keep the main path easy to read: parse, connect, fetch, process, print, clean up.

## Formatting

- Use 2-space indentation throughout.
- Place opening braces on the same line as functions, loops, conditionals, and structs.
- Align closing braces with the statement that opened the block.
- Keep continuation indentation compact and consistent.
- Avoid unnecessary vertical spacing, but leave clear separation between logical blocks.

## Naming

- Use `snake_case` for functions and variables.
- Use `CamelCase` for structs and user-defined types.
- Use descriptive names such as `response`, `tableHtml`, `verify_res`, and `sockfd`.
- Avoid one-letter names except for short-lived loop or iterator variables when the scope is obvious.

## Functions And Control Flow

- Prefer short helper functions with a single responsibility.
- Use early `return` and `continue` to reduce nesting.
- Keep parsing, validation, networking, and output as separate steps.
- Pass read-only inputs as `const` references where practical.
- Keep `main()` as a readable orchestration layer rather than a place for detailed parsing logic.

## Data Handling

- Prefer `std::string` and `std::vector` for text and collection handling.
- Parse external text carefully and validate before using it.
- Treat malformed rows or invalid values as data issues to skip, not as reasons to crash.
- Convert numeric fields explicitly and guard conversion failures.

## Error Handling

- Use `std::runtime_error` with direct, readable error messages for failure paths.
- Check return values from socket, TLS, and parsing operations.
- Surface the reason for failure when possible.
- Keep warning output separate from normal program output.

## Comments

- Keep comments short and useful.
- Comment intent, protocol steps, or non-obvious logic.
- Do not add comments for code that is already clear from naming and structure.
- Prefer one high-level comment over many low-value inline comments.

## Includes And Dependencies

- Group includes in this order: C++ standard headers, system headers, then third-party headers.
- Leave a blank line between include groups.
- Keep only the headers that are actually used.
- Prefer standard library facilities before introducing additional dependencies.

## Output And Rendering

- Keep output logic separate from data extraction.
- Build intermediate structures when they make rendering simpler and clearer.
- Preserve the meaning of the input data, including empty or blank character cells when they carry positional meaning.

## Maintenance Rules

- Remove dead helpers and unused includes when they are no longer part of the active path.
- Favor small, local changes over broad rewrites.
- Keep behavior changes narrow and validate them with the cheapest focused check available.
- Preserve the existing style unless there is a clear reason to improve it consistently.

## Short Summary

Straightline Systems C++ is a direct, systems-oriented style: small helpers, clear names, explicit checks, minimal surprises, and readable top-down execution.