# Release verification

MGR Modern 0.7 targets macOS arm64 and Linux with a C17 toolchain and SDL3.
The automated server tests use SDL dummy video and software rendering.
See [PORTS.md](PORTS.md) for the coverage of individual applications.

## Source checkout

Run the following in a disposable fresh clone. Regeneration is optional.
It verifies the three upstream digests and should leave the tree clean.

```sh
python3 tools/prepare.py
git status --short
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
cmake --build build --target docs
cmake --install build --prefix "$PWD/build/install"
SDL_VIDEO_DRIVER=dummy build/install/bin/mgr --test
SDL_VIDEO_DRIVER=dummy build/install/bin/mgr-color --test
SDL_VIDEO_DRIVER=dummy build/mgr --preview "$PWD/build/demo.bmp"
SDL_VIDEO_DRIVER=dummy build/mgr-color --preview "$PWD/build/color-demo.bmp"
```

## C build without Python

```sh
cmake -S . -B build-c17 -DCMAKE_DISABLE_FIND_PACKAGE_Python3=TRUE
cmake --build build-c17 --parallel
ctest --test-dir build-c17 --output-on-failure
```

The C-only configuration includes seven native suites. With Python the
interactive, startup and filter suites bring the total to ten.
The HTML documentation target also needs mandoc. The checked-in roff
pages install in both configurations.

The desktop tests simulate input. Verify actual pointer motion, keyboard,
system clipboard, display scaling, session lock and log access on the target
host. The original client code retains historical constructs and compiler
warnings. Use trusted inputs.
