# Crashes and their root causes

What crashed (or hung) while porting, and why. "Original" means the mistake is in the released Mac source. The Mac and
PC had little or no memory protection, so many of these reads went unnoticed there. Nearly all were found on the Mac build
with AddressSanitizer, which stops at the first bad access, mostly by random play (`tools/monkey.py`). So this doesn't
say what each would have done on a real Amiga, only that it was wrong.

## Starting up

| Where | Cause | Whose |
|---|---|---|
| `fr_camera_create` (`frcamera.c`) | Setting up the cameras copies arguments from a null pointer. It is in the normal startup path. | Original |
| `render_sorted_objs` and helpers (`gamesort.c`) | The camera's x, y and z were three separate variables, read as an array through the address of the first. A comment says they were reordered to suit the Mac compiler. With another compiler, objects by doors sort wrongly. A loop beside it never moved on to its second entry, which could hang. | Original |
| `lzw.c`, setting the buffers | The write buffer's address is calculated from itself before it is set. Seen by reading, not from a crash. | Original |
| `lzw.c`, writing | Checked for a full buffer only after writing, so one byte too many. | Original |
| `load_small_texturemaps` | Looked up big objects in the list of small ones. | Original |
| Table of 3D models | One byte short. | Original |

## Data formats (needed before anything ran; no single crash)

- The Mac source expects big-endian Mac resource files. The PC's files are little-endian with packed structs, so every
  struct, picture header, font, 3D model and saved game needs converting field by field (`pcdata.c`, `pcsave.c`, `res`).
- The source assumes 32-bit `long` and stores pointers in it, which matters for the Mac test build, not for the Amiga.

| Where | Cause | Whose |
|---|---|---|
| Loading a game with a grid puzzle in the side panel (`pcsave.c`) | The PC keeps the puzzle's rows and columns in three bits each of one byte. The Mac version made them a byte each, so 3 rows of 7 were read as 59 rows of 1. Looking up a node outside the grid then called itself without end, until the stack was full. Found by opening many old saves. | Data format |

## Drawing

| Where | Cause | Whose |
|---|---|---|
| Sprite and texture spans (`fl8lnop.c`, `fl8ll.c`, `fl8nl.c` and others) | Negative texture steps rounded down instead of towards 0, so a span could end one texel before the texture. Rows come from a table, so that read a garbage row address. | C version of the fixed-point multiply |
| `flat8_flat8_smooth_h_double_ubitmap` | Smoothing read one pixel beyond each row. | Original |
| `flat8_get_pixel` | The clip test allowed the column and row just outside. Used when the mouse is over a side panel. | Original |
| `get_handart` (`hand.c`) | Switching weapon in the middle of an attack kept the old weapon's picture number, beyond the new one's list. | Original |
| Rolling picture effect (`gamerend.c`) | Going to a smaller view left the roll larger than the view, so a negative height was copied. | Original |
| `show_obj` (`gameobj.c`) | `all_textures` is a one-byte bool but declared there as an int, so three neighboring bytes were read too. | Original |
| `fr_clip_show_all` (`frclip.c`) | `-1` where `+1` was meant: read before the start of the table. | Original |

## Playing

| Where | Cause | Whose |
|---|---|---|
| `trap_bark_func` (`trigger.c`) | Messages use a shorter event struct than the queue copies, so it copied stack garbage along. | Original |
| `amap_str_delete` (`amap.c`) | Deleting a map note not yet stored gave a negative length to a memory move. | Original |
| `compute_damage` and its caller (`damage.c`) | Special attacks (type beyond the table) indexed the table of hit effects. | Original |
| `add_to_some_page` (`invent.c`) | Picking up software in cyberspace flashes a page button that doesn't exist: write beyond the array. | Original |
| Page buttons (`invent.c`) | Popup built for a null cursor. | Original |
| `event_dispatch_callback` (`event.c`) | A screen region without handlers has a null handler list. | Original |
| `olh_do_panel_ref` (`olh.c`) | Some containers have one content field, not two; the null second one was read. | Original |
| `EDMS_obey_collisions`, `EDMS_control_pelvis`, `EDMS_lean_o_meter` | The physics object behind a handle can be gone (-1), and was used as an index. | Original |
| Loading from the main menu after playing (`setup.c`) | The old player is still in the level when a new one is made. In the test, level 7's creatures and the old player filled all 63 places, so there was no room, and the player ended up at 0,0 in solid rock. | Original flow |
| Arriving at a level (`setup.c`, `physics.c`, `saveload.c`) | The player is first made at the old level's coordinates, which can be inside rock on the new one. The physics can fling them off the map, which queues the player's own object for destruction, and it is destroyed after the level has loaded. The queue wasn't emptied between levels either. Found with random seed 3171, in the test's jumps between levels. | Original |
| `insert_viewer_position` (`cone.c`) | Hang: the loop halves a copy of the viewer's position but tests the position itself, so it never ends when the viewer is off the map. | Original |
| `are_you_there` (`collide.cpp`) | Looks up the collision table with a position off the map. | Original |
| `EDMS_cast_projectile` (`ftl.cpp`) | A shot that travels past the edge of the level is only stopped at coordinate 99, but the collision table is looked up at 1.47 times the coordinate, so it was read beyond its end. Found by random play (seed 7038), with a beam weapon. | Original |
| `mfd_keypad_expose` (`mfdfunc.c`) | **Keypads take three digits, but the text for them had room for two** and the end mark. The third digit wrote past the end of the array on the stack. Every keypad code in the game does this. | Original |
| `compute_complex_loadage` (`objload.c`) | **Some creatures throw grenades, but the grenade's picture is only loaded if the level or the player has one.** Otherwise it drew from memory that was already freed. It only shows after arriving from a level that did have that grenade. | Original |
| `mfd_gump_expose`, `gump_pickup` (`mfdgump.c`) | The panel with the contents of a crate or body, still open after going to another level, looked into an object there that isn't a container. | Original |
| `shodan_phase_in` (`gamesys.c`) | Hitting SHODAN's avatar in cyberspace pushes back her face on the screen, also when it isn't there. **Then it cleared bits at address 0 and up, which on an Amiga is the operating system's memory.** Found by random play (seed 2084). | Original |
| `load_current_map` (`saveload.c`) | What is to be removed from the physics is kept in a list until the end of the frame. Dying in cyberspace changes the level before that, and the new level's physics were then told to remove the old one's objects. Found by random play (seed 2095). | Original |
| `draw_raw_res_bm_extract` (`tools.c`) | **The Continue screen drew from memory that was already freed**, with `INTRO.RES` from the CD's `HD/DATA` or a Steam version: its picture is 320x320, too big for the fixed buffer. See `STEAM-DATA.md`. | Original |
| `language_change`, `init_load_resources` | Not a crash but an end with an error message: French or German without `MFDFRN.RES` or `MFDGER.RES`, which the Enhanced Edition lacks. Now with the English art. | Original |

## Didn't crash, but didn't work

| Where | Cause | Whose |
|---|---|---|
| `elevator_use` (`objuse.c`) | Elevators said nothing and went nowhere: all of the function is inside `#ifdef ELEVATOR_PACKRAT`, which nothing in the released Mac source defines. The PC game's elevators work, so it was built with it. | Released source |
| `wide_finish` (`frsetup.c`) | **The mouse pointer went missing over the 3D view.** With wide pixels on, drawing "what is under the mouse" left the canvas filling everything with black, and the option put that setting back each time. The pointer was drawn black until something else changed it. Seen on a real CD32. | The port |
| `uiSetCursor` (`cursors.c`) | Chose the pointer's shape for a position that was never filled in. | Original Mac source |
| `amap_ms_callback` (`amaploop.c`) | **Nearly every click in the map's box with N, W, E and S went north**: the numbers were for the Mac's box at 640x480. The keys were right. Found by `tests/play/map.txt`. | Original Mac source |
| `tictactoe_drawwin` (`mfdgames.c`) | **The game crashed when somebody won at tic-tac-toe**, one of the minigames from cyberspace: a Mac text format (`%S`) went to the ordinary `sprintf`. Found by `tests/play/games.txt`, like the next three. | Original Mac source |
| `games_handle_ttt` (`mfdgames.c`) | Compared squares with pixels, so a click beside the tic-tac-toe board could set a wrong square or skip a move. | Original Mac source |
| Eel Zapper (`mfdgames.c`) | The right mouse button didn't fire the right boat; only Shift or Ctrl with a click did. | Original Mac source |
| High scores (`mfdgames.c`) | A player's name of 8 letters or more was copied without its end. | Original Mac source |
| `check_panel_ref` (`gamesys.c`) | Whether to leave a panel open was decided by a variable that was never set. | Original Mac source |
| `message_info` (`tools.c`) | A message of 80 letters or more was copied without its end, and read on from there. Found by setting off traps at random. | Original Mac source |
| `EmailSchedEvent`, `BarkSchedEvent` (`trigger.h`, `bark.h`) | Delayed e-mails and spoken messages were shorter than what is copied of every event, so bytes behind them were read. | Original Mac source |
| Texture choice (`wrapper.c`) | With the mouse button held on "Textures" in the options, the choice kept changing and all textures were loaded again and again until it was let go. | The port |

## Caused by the tests

- Random seed 3000: the test's jump into cyberspace left the "way back" pointing at another level's place, so the player
  returned into solid rock. The same jump skipped setting up cyberspace's palette table. The game does both itself.
- Teleporting the player into the rock at the edge of the map makes the view code read outside the map. The game never
  puts the player there.
- The test's jump to another level (`meet`) while the map was over the whole screen left it without a font. Time stands still
  there, so the game itself never changes levels then.
- Setting off level 1's hints for its creatures' rounds never ended, as they lead round in a circle. The game never sets them off.
- Things given to the player by a script had no picture until the next level was loaded, and taking one in the hand crashed. In
  the game, whatever can be picked up has its picture loaded.
