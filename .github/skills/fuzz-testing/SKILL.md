---
name: fuzz-testing
description: Build and run the Plejd Matter bridge's defensive libFuzzer tests for untrusted BLE and state-parser inputs.
---

# Defensive parser fuzzing

Use the fuzz target at `tests/fuzz` to exercise code in this product that
accepts untrusted Plejd BLE data. This is a defensive robustness and security
test, not a claim that fuzzing proves the complete Matter stack secure.

The current scope is:

1. `PlejdBridge::State::HandleLastdata`
2. `PlejdBridge::State::HandleLightlevel`
3. `PlejdBridge::ThermostatState::Decode`
4. `PlejdBridge::Crypto::CryptLastdata` before parser dispatch
5. The Plejd GATT authentication callback state machine with fragmented reads
6. Light, thermostat, and scene provider updates with arbitrary Matter cluster,
   attribute, error, and value inputs
7. Sequences of parser operations against one state object

Matter SDK socket, TLV, and Interaction Model decoding is not reimplemented by
the application. Provider fuzzing starts at the application's decoded Matter
callback boundary; raw Matter packet fuzzing belongs in the SDK harness.

Build with Zephyr's `native_sim/native/64` and LLVM libFuzzer. A host Clang with
libFuzzer is required; set `ZEPHYR_TOOLCHAIN_VARIANT=host/llvm` and ensure
`clang` is on `PATH`.

```sh
export ZEPHYR_BASE="$PWD/zephyr"
export ZEPHYR_TOOLCHAIN_VARIANT=host/llvm
west build -b native_sim/native/64 tests/fuzz -d build-fuzz
```

Generate the committed synthetic seed definitions and run a bounded campaign:

```sh
python tests/fuzz/make_corpus.py /tmp/plejd-fuzz-corpus
ASAN_OPTIONS=detect_leaks=0 \
  build-fuzz/fuzz/zephyr/zephyr.exe \
  -runs=100000 -max_len=256 /tmp/plejd-fuzz-corpus
```

The target uses AddressSanitizer and UndefinedBehaviorSanitizer. If a failure is
found, preserve the reproducer and replay it directly:

```sh
ASAN_OPTIONS=detect_leaks=0 \
  build-fuzz/fuzz/zephyr/zephyr.exe -runs=1 path/to/reproducer
```

Treat every reproducible crash or sanitizer report as a bug. Add a minimized
input as a normal unit test when practical, fix the root cause, then rerun both
the affected unit tests and the fuzz target.

When extending coverage, prioritize bytes and lengths that reach memory access,
state transitions, or cryptographic/decoding boundaries. Add valid seeds for
new paths, but never use real pairing material, credentials, or captured
private diagnostics in the corpus.

For additional BLE coverage, prioritize monitor notification length checks,
authentication callbacks, GATT discovery state, and then advertising parsing.
Avoid duplicating Zephyr's own tests when the application only forwards already
validated Bluetooth structures.
