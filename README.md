# Scripting-Language-Project

An interpreted scripting language written in C++20, with its core data structures (vector, string, hash map, arena) implemented from scratch.

## Requirements (Fedora)
```
sudo dnf install gcc-c++ clang clang-tools-extra cmake ninja-build \
  libasan libubsan cppcheck valgrind gdb doctest-devel
```

## Build and test
```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build
```

## Run
```
./build/lang            # start the REPL
./build/lang file.lang  # run a script
```

## Layout
- `src/ds/`: hand-written data structures
- `src/lexer/`, `src/parser/`: tokens and AST
- `src/sema/`, `src/runtime/`, `src/interp/`: resolution, values, evaluation
- `tests/`: doctest unit tests
- `examples/`: sample scripts

## Contributing
See [CONTRIBUTING.md](CONTRIBUTING.md). AI-generated code is not accepted.