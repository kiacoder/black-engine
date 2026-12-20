# Win32 replay showcase

Build the opt-in Win32 sample with `-DBLACK_2D_WIN32_SAMPLE=ON`.
Run `black_2d_win32_sample.exe` without arguments for interactive play.

| Key | Action |
| --- | --- |
| Arrows | Move; reach the green goal |
| D | Play the built-in winning run |
| T | Replay your current recorded run, or return to live play |
| Space | Pause or resume playback |
| N | Advance one frame while paused |
| Home | Rewind the replay to tick zero and pause |
| R | Start a new live run |
| Esc | Close |

Live recording is in memory only, limited to 36,000 simulation ticks. The
window identifies a full recording and refuses to replay an incomplete run.
Replay ignores movement keys and never mutates the preserved live run.
The title shows the playback cursor, status, and whether the goal was reached.
`--smoke` checks the native key messages, displayed title and offscreen GDI blit
without opening a visible window.
