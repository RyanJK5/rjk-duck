# CLAUDE.md

rjk-duck is a C++26 type-erasure library built on static reflection (P2996). It needs GCC trunk with `-freflection`.

## Layout

- `src/`: library sources. Edit these.
- `include/rjk/duck.hpp`: **generated** single header, which the tests and users include. After editing `src/`, run `python3 scripts/single_header.py` and commit both. CI fails on drift.
- `src/generated/`: produced by `scripts/generate_operators.py`. Don't edit by hand.
- `docs/`: user docs. Update them in the same PR as any behaviour change.

## Building

```sh
cmake -G Ninja -B build -DCMAKE_CXX_COMPILER=<gcc-trunk>/bin/g++ -DRJK_DUCK_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build --target rjk_duck_tests --parallel
ctest --test-dir build/tests --output-on-failure
```

- **Never compile with `-g`:** GCC trunk crashes on it. For Debug, pass `-DCMAKE_CXX_FLAGS_DEBUG=-O0`.
- **Compiler bugs:** known GCC trunk bugs are tracked on #28.
- **Builds are slow:** while iterating, configure with `-DRJK_DUCK_UNITY_BUILD_TESTS=OFF` and compile only the test file you changed.

## Code and tests

- Format with `python3 scripts/format.py` (clang-format 23.1.5: `pip install clang-format==23.1.5`); CI checks it. Wrap code clang-format mangles, like `typename [:x:]`, in `// clang-format off`/`on`.
- Prefer brace initialization: `Widget w{1};`, `int count{};`, `return T{x};`.
- Every bug fix or feature comes with a test. Give each negative `static_assert` a nearby positive control, so it can't pass vacuously.
- TODOs reference an issue: `// TODO(#NN): ...`. Otherwise, don't refer to issues, PRs or anything else on GitHub in code or comments; explain the reason in place.

## Workflow

- **Branches and PRs:** one branch and PR per issue, named `<type>/<issue>-<slug>`. Put `Closes #N` in the body.
- **Labels:** add fitting labels to every issue and PR from the existing set (`gh label list`).
- **Reviews:** after opening a PR, wait for the Claude Code Review check to finish, then address each of its comments and reply to it. A comment about a separate problem becomes an issue, as under Scope.
- **Scope:** if you find a separate problem, open an issue for it instead of fixing it in the same PR.
- **Ask first** before merging, force-pushing, pushing to `master`, or closing someone else's issue or PR.

## Writing

Keep PR descriptions, issues, code comments and GitHub comments short. Do not provide any additional info.
- **PRs:** what changed.
- **Issues:** a minimal repro and the expected behaviour.
- **Code comments:** explain *why*, not *what*.
