# MGR Modern 0.7

Two SDL3 servers share 117 compiled clients and tools, nine shell utilities,
the original Bellcore 0.69 sources, both font distributions and 164 manual pages.

| Run from the build directory | Server | Raster library | CMake target |
| --- | --- | --- | --- |
| `./mgr` | Monochrome | libbitblit.a | MGR::BitBlit |
| `./mgr-color` | 256 indexed colors | libmgrcolor.a | MGR::Color |

Choose the executable when you start MGR. Both can run at once in separate
SDL windows. Each has its own PTYs, windows and palette. To try color, enter
the following in a shell **inside mgr-color** after the opening screen.

```sh
set_colormap
printf '\0332jRed text \0333jGreen text \0334jBlue text\0331j\n'
colormap 0 7
screendump > pane.mgr
show < pane.mgr
```

## Build

Use a POSIX host with PTYs, a C17 compiler, CMake 3.20+ and SDL3 3.2+
development files. The C build works offline with the checked-in sources
and tables. Python 3.9+ enables three additional test suites, source
regeneration, HTML documentation and the bundled chess opponent. For an
explicit C-only build add `-DCMAKE_DISABLE_FIND_PACKAGE_Python3=TRUE`.

On an Apple Silicon Mac, use a native arm64 terminal with Xcode Command Line
Tools and Homebrew installed.

```sh
brew install cmake sdl3
cmake -S . -B build -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_PREFIX_PATH="$(brew --prefix sdl3)"
```

On Debian 13 or another Linux release packaging SDL3, use the equivalent of

```sh
sudo apt install build-essential cmake libsdl3-dev
cmake -S . -B build
```

If SDL3 is installed in a custom prefix, pass `-DCMAKE_PREFIX_PATH=/path/to/prefix`.
Then on either platform run

```sh
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/mgr
```

## Install and use the applications

Install into a user-owned directory. The desktop adds its own application
directory to the shell search path. Launchers and clients must stay together.

```sh
cmake --build build --target docs    # optional HTML, requires Python and mandoc
cmake --install build --prefix "$HOME/.local/mgr"
"$HOME/.local/mgr/bin/mgr"
man -M "$HOME/.local/mgr/share/mgr/man" mgr
```

Press a key at the opening screen. In an MGR shell try these commands one at a time.

```sh
mgrshowfont broadway-8x16 default-8x16
loadfont -c "$MGR_DATA/font/broadway-8x16" 3
font 0
mnew clock2
ico -sleep 1
```

The installed launcher sets MGR_DATA. For a direct build-tree launch use
`MGR_DATA="$PWD/portable" ./build/mgr` for the loadfont example.
The font viewer accepts packaged names. The server matches names against
583 compiled bitmap faces, with printable ASCII sampled into 8×16 cells.
Use slots 1–99 per window. Slot zero restores the default. Hershey rendering
uses 12 separate vector fonts. The icon catalog contains 355 one-bit images.
The terminal never opens arbitrary paths sent by a client. For local pictures
use `mgrview -o picture.mgr` with a one-bit image.

The public bin directory contains mgr and mgr-color. Inside MGR the historical cut
command takes priority over /usr/bin/cut. Standalone filters are also in
libexec/mgr. See [PORTS.md](PORTS.md) for coverage and limitations.

## SDK

The install tree provides libmgr.a, libbitblit.a, headers under include/mgr,
a pkg-config file and a CMake package. Include `<mgr/client.h>` before
using the original macros, and `<mgr/blit.h>` for memory bitmaps.
An external CMake client can link both libraries with

```cmake
find_package(MGR CONFIG REQUIRED)
target_link_libraries(my_client PRIVATE MGR::Client MGR::BitBlit)
```

Pass the install prefix in CMAKE_PREFIX_PATH. For pkg-config add the
installed lib/pkgconfig directory to PKG_CONFIG_PATH and use
`pkg-config --cflags --libs mgr`. See tests/sdk.c for a small consumer.
For indexed drawing link MGR::Client and MGR::Color, or use
`pkg-config --cflags --libs mgr-color`. The raster libraries export common
symbols. Select one per executable. See mgrcolor(3) for indexed operations.
The monochrome library exposes the API in mgrblit(3). The historic device
driver ABI is documented separately. The TeX archive is internal to texmgr.

## Containers and documentation

Run these commands from the source root. Both Dockerfiles use Debian 13.
The application build runs all CTest suites and installs to /stage.
The build stage retains the Linux CMake tree in /opt/mgr/build.
The default stage runs the installed desktop as an unprivileged user.
A visible desktop needs a display connection. The tests use dummy video.

```sh
docker build --target build -t mgr-build:0.7 .
docker build -t mgr-modern:0.7 .
docker run --rm -e SDL_VIDEO_DRIVER=dummy mgr-modern:0.7 --test-extra
docker build -f Dockerfile.docs --output type=local,dest=build/site .
```

Open build/site/index.html. The independent documentation build uses Python
and mandoc. It exports 164 pages in roff and HTML plus the archived text
of the Bellcore programmer's manual and HOWTO. Run
`python3 tools/docs.py build/site --html` for the same pages without SDL.
The normal CMake build generates roff in build/docs/man. Running the docs
target before installation also installs the HTML index in share/mgr/docs.

## Bellcore opening screen

Normal, `--demo` and `--interactive` launches wait at the animated opening
screen. Press any key to continue. The initial key is consumed before PTYs
start. The 16×16 coffee cup appears on the patterned root for about a second
so it remains visible on fast machines.

The C17 port of src/mgr/copyright.c projects 256 stars using two fixed-point
rotation steps every 100 ms. It reserves the two original rectangles for
the eight 181×181 globe frames and the 472×83 copyright notice. SDL uses
the requested RGB colors directly and the 2B/3R/3G palette for stars.
The original icon/server files ball_1 through ball_8, cr and mouse_cup
come from mgrusr-0.69.tgz. Choose mgr-color for indexed windows.

To capture a complete run with the SDL software renderer and a simulated
Space key, create an empty directory for 114 BMP frames (about 340 MiB).
Use an absolute path because the client launcher changes directories.

```sh
frames=$(mktemp -d)
./build/mgr --record-startup "$frames"
ffmpeg -framerate 10 -i "$frames/%04d.bmp" -c:v libx264 -crf 12 -pix_fmt yuv420p startup.mp4
```

## Interactive desktop

Run `./build/mgr --interactive` to start Clock, Maze, Chess and mgreyes
together. Click an inactive pane once to raise it. Hold the left button
on the active pane for the MGR system menu. **Option-click on macOS or
Alt-click on Linux** substitutes for the middle mouse button if the host
desktop allows it.

| Client | Controls |
| --- | --- |
| Clock | Hold middle, slide to **disable alarm** or **enable alarm**, then release. Hold right to view the alarm time. The demo uses `./clock -s 07:30`. Run `./clock` for its automatic five-column window. |
| Maze | Use F or Space to go forward, B to back up, L and R to turn, and Q to leave. Use lowercase letters. The lower map tracks your position. |
| Chess | Middle-click the piece, then middle-click its destination. White moves first. Try e2 then e4. Use `q` followed by Return to leave. |
| mgreyes | Move the pointer anywhere on the desktop. Use the left menu to reshape the window. Type `q` to leave. |

The commands in the table run from the build directory. The MGR window
menu's destroy action also closes a client and its shell. The original
clock is digital and polls every 15 seconds. Visual inversion is supported.
The client bell has no sound backend.

### Compatibility choices

The four application translation units come unchanged from the 0.69 source
archive. The C17 host and the client compatibility layer are separate.
The build accepts historical K&R declarations in the clients. It keeps
assertions enabled for mgreyes because the original makes its pointer
query inside an assertion. The generated libmgr event helper uses the
modern fd_set typedef in place of the old structure tag.

- **Maze** uses a local datagram pair to echo its own position and translates
  the old integer select mask. This is solo play. No network packets or
  mazewar service are required.
- **Chess** is the original MGR board and input client. Its separate
  /usr/games/chess dependency is replaced by a local Python process that
  speaks the same move and board protocol. It checks legal moves, promotes
  pawns to queens and chooses a simple reply. No external chess program or
  pip install is needed. Build-tree chess records its source path and uses python3 from PATH.
  Rebuild if you move the project. The historical client has no restart
  dialog. Relaunch after game over.
- The opponent and the bundled python-chess 1.11.2 core by Niklas Fiekas
  are separate GPLv3-or-later software. Source and licence are in
  compat/engine. The unmodified core is chess/__init__.py from the
  [chess 1.11.2 source distribution](https://pypi.org/project/chess/1.11.2/).
  Original MGR licensing remains in COPYRIGHT.

### Protocol additions

Each window has its own downloaded menu definitions, actions and event
strings. Supported events include mouse press/release with window-relative
%p coordinates, activation, coverage, move, reshape and redraw. Positive
menu selections bind to middle, negative to right. Limits are seven numbered
menus, 12 rows each, 47 bytes per label, 79 per action, 127 per event and
2047 per download. The server consumes oversize payloads without rendering
them as text. App actions target noncanonical terminal sessions.
Follow linked menus by moving right and return by moving left. Each menu
can link to a further page. Alternate windows share the original PTY.
Window queries, messages and cut-buffer events support the original demos
to varying degrees. See PORTS.md for test coverage.
The new commands also include global mouse queries, overstrike text,
text regions, window size requests and saved menu/event state.

## Original graphics demonstration

From the project root after building, run `./build/mgr --demo`. This opens
three /bin/sh sessions beside the executables, launches Hilbert and String Art
across the top, and runs Bellcore’s raster test below. Press Return in the
bottom window after each operation. Step through to function 6 for XOR.
The raster test switches its PTY to raw input. Finish all 16 steps or use the
window menu to destroy that pane. Ctrl+C stops String Art.

To run programs individually, start `./build/mgr` from the project root and
enter one command **inside** a shell in MGR. Use a fresh pane for each example.
If using a multi-configuration generator, substitute the directory containing
the executables for build.

| Command inside MGR | What to look for |
| --- | --- |
| `./build/grid 32 24` | Grid at 32 × 24 pixel intervals. Always give both arguments or neither. |
| `./build/hilbert` | Packed relative vectors draw a space-filling curve, then the prompt returns. |
| `./build/bounce -s` | Animated XOR line trail. Ctrl+C stops it. |
| `./build/grav -s` | Bouncing circle with a monochrome trail. Ctrl+C stops it. |
| `./build/stringart` | A new 343-line design every three seconds. |
| `./build/test_rop` | Source, destination and the result of each Boolean operation. |

The original clients expect a controlling terminal. Run them in MGR. The
shell uses TERM=mgr. For a headless example, run
`./build/mgr --preview "$PWD/demo.bmp"`. This drives the real raster test
to XOR, captures the SDL frame and exits. Use an absolute output path because
demo mode changes directory to the executables.

## Drive the desktop

Two 80×24 interactive /bin/sh sessions start on a 1152×900 one-bit desktop.
Set MGR_SHELL to an absolute executable path to choose another shell.
Resize the host window to scale the whole desktop. Use reshape to change a PTY's actual size.

### Command button

Click an inactive window to bring it forward. The thick border identifies the keyboard target.
Hold **left** over the active window or background, slide vertically and release on the
highlighted row. Moving above or below the choices cancels. Escape cancels a pending operation.
Right opens the system menu if the application has no right-button binding.

| Where | Command | Gesture after choosing |
| --- | --- | --- |
| Background or leftmost two pixels | new window | When the box appears, drag between opposite corners. The minimum is 5 columns by 2 rows. At eight windows the option disappears. |
| Background | redraw | Refresh the frame. |
| Background | quit | Press again, slide to really quit and release. |
| Active window | reshape | Sweep a replacement rectangle anywhere. Size rounds down to whole cells. Check with stty size. |
| Active window | move | Move the XOR outline without holding a button, then click to place. |
| Active window | cut | Sweep text with the scissors. Left replaces the buffer. Middle or right appends. Text remains in the shell. |
| Active window | paste | Insert the first printable ASCII line, up to 4095 characters, without submitting it. Middle-click pastes when the application has no middle-button binding. |
| Active window | bury | Send the shell to the back. |
| Active window | destroy | Immediately hang up the chosen shell. Unsaved work can be lost. |

Ctrl+C interrupts the shell. Command+V or Ctrl+Shift+V pastes. Command+Q or
Ctrl+Shift+Q brings up confirmation. The host window close control exits directly.
Closing the last shell leaves the background menu available.

### Bellcore visual reference

The normal five-pixel frame follows src/mgr/defs.h and border.c. Four outer
pixels are black for focus, two otherwise. The remaining pixels are white.
The non-STRETCH menu variant follows data.c and get_menus.c, with a three-pixel
frame, one pixel of text padding, 18-pixel rows and inverse highlighting.
The assets directory includes unmodified icon/server files from mgrusr-0.69
for the pattern, arrow, scissors, box and bull's-eye. The first three pointers
use black and white planes. The single-plane menu target uses XOR.
The SDL host retains its own frame. System locking and suspension are omitted
from confirmation. Client menus use the same rendering as system menus.

Try this in the first shell. It should clear the pane, position the cursor and print reverse video.

```sh
printf '\014\0334,2M\033iMGR 0.69\033n\n'
```

## Scope and source provenance

The source tree includes the original compressed files in `upstream/`,
expanded source in `bellcore/`, compatibility copies and generated build
inputs in `portable/`, and the C17 ports in `src/` and `apps/`.
Use `python3 tools/prepare.py` after editing the import tools or manuals.
The importer checks the SHA-256 of [mgrsrc-0.69.tgz](https://www.hack.org/~mc/mgr/mgrsrc-0.69.tgz).
`tools/import.py` reads Bellcore's 16 raster expressions from
`src/libbitblit/newport1/blit.C` and adapts the point-in-window routine from
`src/mgr/intersect.c`. It embeds the default 8×16 font, using the 96-byte row
stride described by the original font format. The font, icons, mgr.h and window.h are from
[mgrusr-0.69.tgz](https://www.hack.org/~mc/mgr/mgrusr-0.69.tgz)
(SHA-256 48b9a6e64a7970e7e4055e9290d626bf87f961128c5502ae545b7acf158656fc).
The additional bitmap faces are from
[mgrusr-morefonts-0.69.tgz](https://www.hack.org/~mc/mgr/mgrusr-morefonts-0.69.tgz).
The import checks both user archives against their SHA-256 digests.
The original source archive includes case-sensitive paths. The extractor
adds -uppercase to Misc, Movie and Pixrect in bellcore/ to preserve case distinctions on macOS.
The two original Pixrect files Sun.c and sun.c appear as Sun.c and
sun-lowercase.c. The archive preserves every original name. Inspect a single file on any filesystem with

```sh
tar -xOf upstream/mgrsrc-0.69.tgz src/mgr/put_window.c | less
```

### Port boundaries

- `tools/clients.py` copies the original example, test and selected libmgr
  sources into portable/ and prepares compatibility variants. CMake pre-includes two missing
  standard headers. For test_rop only, the compiler renames the historical
  void main and tools/rop_main.c provides a standard C17 entry point.
- `tools/import.py` imports the original clipper, masks and truth tables from
  newport1/blit.C. src/blit.c replaces the unsequenced pointer macros with
  explicit 32-bit word operations, including unaligned reads and overlapping
  copies in either direction. Text, graphics and scrolling share one raster.
- The signed parameter scanner comes from put_window.c with bounds added.
  The C17 dispatcher ports the text and graphics paths used by these clients
  from put_window.c and win_subs.c. It handles binary GRUNCH vectors and
  one-bit downloads across PTY reads. Fifty off-screen bitmaps per window are
  supported, each up to 2048 × 2048. Coordinates use a 1000-unit space or
  absolute pixels. The cut buffer tracks characters and cannot recover text
  from graphics. Pixel-positioned text, ellipses and arcs use the same raster.
- The indexed server accepts 1-bit and 8-bit bitmap loads. Depth-eight files
  contain palette indices. Capture the palette with `colormap 0 255 > colors`
  and restore it using `colormap - < colors`.
- Read [PORTS.md](PORTS.md) for changes to hardware clients, protocol limits
  and runtime dependencies. Terminal cells remain fixed at 8 by 16 pixels.

No root privileges or special device permissions are required at runtime.

## Verification

CTest runs ten suites with Python and seven without it. The startup test reads back SDL frames and checks
all eight globe images, the notice, star movement and the cup mask against
the original assets. Version 0.7 was tested on macOS arm64 and Debian 13 arm64 with SDL dummy
video. The extra client suite checks mgrshowfont, ico, clock2, mgrload and
mgrbd through PTYs. The desktop test also verifies the original trans bitmap
round trip and a second PTY opened by mnew. The SDK and filter tests exercise
vector fonts, bitmap I/O, image rotation, compression, VGA conversion and
movie records. The interactive suite launches four clients,
toggles both alarm menus, tests press and release, walks the maze, rejects
e2-e5, verifies e2-e4 and the reply, moves the pupils and resizes the eyes.
Run `./build/mgr --test-interactive "$PWD/interactive.bmp"` for an SDL capture.
The clients test launches the six earlier programs through
real PTYs, checks exact grid pixel coverage, observes vector and circle output,
and verifies four quadrants for each of the 16 original raster test operations.
The independent BitBlt test compares 3,840 cases against a pixel oracle and
splits a mixed binary protocol stream at every byte boundary. The desktop
test uses dummy video and software rendering. It checks
all 64 raster truth-table inputs, split escape sequences, scrolling, two real
PTY shell commands, border and icon pixels, menu selection, move, new window, PTY resizing, destroy, copy/paste and SDL frame
presentation. Pointer events are simulated. Check physical keyboard input,
clipboard integration, pointer scaling and native display presentation on
each host separately. The workflow in .github/workflows is ready for a GitHub
repository. It does not run just by unpacking this project.

See COPYRIGHT for the original Bellcore terms, including restrictions on sale
for profit. Preserve notices and check individual components before distribution.
