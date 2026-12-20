# The Lottie corpus of mlibs.lottie's tests

Files taken as they are published, read by `tests/corpus_test.cpp`.

| Directory | What | Source | Licence |
|---|---|---|---|
| `spec` | the specification's examples (`docs/static/examples`, 16) and its valid test animations (`tests/animations/valid`, 8, named `test-<name>`) | [lottie/lottie-spec](https://github.com/lottie/lottie-spec) at tag 1.0.1 (c11561450f51bbd7d94d0d455bca9dab654936ac) | the specification's sample code: MIT ([License.md](https://github.com/lottie/lottie-spec/blob/1.0.1/License.md)) |
| `spec-invalid` | its invalid test animations (`tests/animations/invalid`, 2) | the same | the same |
| `skottie` | every Skottie test animation of at most 10,000 bytes (`resources/skottie`, 51) | [google/skia](https://github.com/google/skia) at 6b67e1ef21cd42bfdcbbf51ed7e7be230d5b0527 | BSD-3-Clause ([LICENSE](skottie/LICENSE)) |

The schema the specification's files are held to is `../../schema/lottie.schema.json`: the specification's JSON Schema 1.0.1 as published at https://lottie.github.io/lottie-spec/1.0.1/lottie.schema.json (sha256 a6adf87565bfbc94c73b1a5310569fbe53dd7d54df0060dada00559c2a030296), under the Community Specification License 1.0.
