# Working on MGR Modern

- Keep upstream/ and assets/default-8x16 byte-for-byte intact. Compare with the archived Bellcore code before changing protocol behaviour. Preserve copyright notices.
- Target C17, SDL3, Linux and arm64 macOS. Keep the host UI on the main thread. Keep PTY I/O nonblocking and bounded. Use explicit-width types for bitmap words.
- Build with cmake -S . -B build and cmake --build build --parallel. Run ctest --test-dir build --output-on-failure after edits. Use clang-format on changed C files.
- Keep test video on the dummy driver. Never run the original installation scripts or install setuid tools.
- Record which platforms were actually exercised. Do not claim client compatibility from shell tests.

## Compatibility and follow-up

- Build unmodified examples from the archive via tools/clients.py. Keep the original client headers intact. Put any adaptation in a separate target or wrapper.
- Exercise the three-client demo on native macOS arm64 and Linux. Test the system clipboard and coordinate mapping with a real pointer.
- Keep the interactive client test and split-payload tests. Extend flat menus with linked submenus and additional event substitutions. Keep the Maze transport local unless explicitly changed.
- Add ellipse and arc operations, full bitmap transfers and pixel-accurate text positioning. Retain the pixel oracle and original test_rop as regression tests.
