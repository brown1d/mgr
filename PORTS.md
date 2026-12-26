# Application coverage

The original 0.69 sources and both user archives are bundled under upstream.
The complete source distribution is expanded in bellcore. CMake builds
from the tracked portable, bellcore, apps and src trees. Original client headers and default-8x16 remain unchanged.
No historical installation script, setuid program or console driver is used.

## What the tests cover

| Evidence | Programs |
| --- | --- |
| PTY drawing or interaction | grid, hilbert, bounce, grav, stringart, test_rop, clock, maze, chess, mgreyes, mgrshowfont, ico, clock2, mgrload, mgrbd |
| PTY protocol | trans compares 204 binary bytes. mnew runs a command in another pane. |
| Filter round trips | pbmrawtomgr, squeeze, unsqueeze, rotate, mgrfont2vga, vgafont2mgr, to_ascii, to_binary |
| SDK | MGR debug output, Hershey roman.s, bitmap allocation, non-word-aligned file I/O and pixel reads |

## Other built commands

These compile and install with their manuals. Full interactive behavior
has not been verified. Use the archived programs with trusted inputs.
Several still use historical C declarations and generate compiler warnings.

- Graphics and desktop tools include cycle, walk, oclose, browse, clock3,
  close, cut, ify, setname, mclock, mgrsclock, mgrplot, mgrsketch, mgrview,
  mphoon, mphoon_big, mphoon_small, pilot, startup and window_print.
- Terminal and mail clients include hpmgr, iconmail, iconmsgs, mgrbiff,
  mgrmail, mgrmsgs, omgrmail, mgrmode, mless, mvi, resetwin, set_termcap,
  ismgrterm and nonmgrterm.
- Format tools include ascfnt, bdftomgr, bitmaptoc, fntasc, font2text,
  fontinfo, fonttoc, gropbm, pgmrawtomgr, ppmrawtomgr, text2font, widths
  and xbm2mgricon. The last is a historical example writing tex-vf.
- Additional demos and specialized clients include client, do, menus, send,
  event, half, hfont, many, test_menu, pgs, texmgr and vcr.
- Shell helpers include bury, c_menu, color, cursor, font, loadfont, menu,
  shape and square. The compiled resetwin and mgrshowfont cover the archive's
  duplicate resetwin and obsolete showfont scripts.

## Additional ports in 0.7

- The desktop test runs screendump through show, launches a nested shell in
  mtx, checks its result and returns to the parent before creating two
  alternate windows with many. It runs against both servers.
- rmgr uses the same single-connection text multiplexer as mtx. These tools
  support one to six shells. They omit detach, socket services and nested
  MGR graphics. Run them in an existing MGR session. Ctrl-A q closes the group.
- mgrmag and zoom use a separate SDL view of the invoking pane. snap,
  screendump, show and fade also operate on one pane. No host screen access
  is required. overlay saves and restores a temporary pane layer.
- colormap, set_colormap, setcolormap2 and invert_color use MGR palette
  messages. The monochrome server uses the first two entries. mgr-color
  keeps an eight-bit index per pixel and separate text and graphics colors.
- mgrstat replaces the Sun stat client to avoid hiding the system stat
  utility. It graphs CPU use. ether graphs aggregate interface traffic.
  Their --once modes are tested. Counter rollover can lose one sample.
- mgrlock delegates locking to System Events on macOS or loginctl on Linux.
  set_console reads the host log with existing permissions. Neither command
  is run in the tests. Check OS integration locally before relying on it.
- The filter suite covers pbmstream, pnmstream, pbmtoprt, epsfilter,
  hp_raster, lasergrafix, tjfilter, play_data --dump, time_it, get_maps,
  shrink, shrink_map and ft2fnt. Printing tests check bytes only.
  Movie tools handle the uncompressed big-endian monochrome record format.
- ft2fnt accepts the ASCII export described in the [UNIX PC cfont manual](https://www.bitsavers.org/pdf/att/3b1/999-801-312IS_ATT_UNIX_PC_System_V_Users_Manual_Volume_1.pdf#page=113).
  The original binary reader depends on UNIX PC sys/font.h and remains in
  bellcore/src/clients/Ft2fnt. dmgr and ak_eyes are adapted archive clients.

## Limits

- The protocol supports a subset of historical menu flags, substitutions
  and status queries. Sessions have eight panes, sixteen saved environments
  per pane and a four MiB reply queue per PTY. Drain replies between large
  requests. Unopened half-window slaves expire after ten seconds.
- Server-side named saves are private to the pane and keep eight snapshots.
  They expire when the pane closes. Arbitrary host files and other panes
  cannot be opened by a save escape sequence.
- The port has fixed terminal cells and limited ANSI handling. It omits
  hardware cursor shapes, raw console control, scrollback, network Maze
  and hardware-specific framebuffer drivers. Original historical manuals
  are included for reference. Use the modern pages for supported options.
- pgs expects a historical Ghostscript MGR driver. texmgr needs matching
  TeX fonts. Mail and message clients expect historical spool layouts.
  mless and mvi need external programs. Physical input, system clipboard,
  native GUI appearance and untested application workflows need host checks.
