# Export error handling and replay lifetime

B-061 through B-066 adopt Ahura's H-001–H-003 review (c215786, d2e6a6f, 7203a45) into the 2D branch. Both image CLIs explicitly check stream opening and close/flush status before reporting success. Replay refuses existing input/output aliases, including hardlinks and symlinks. The alias check assumes paths are not concurrently changed; it is not an atomic security boundary. Existing destination files may be partially written on I/O failure; atomic replacement is not implemented.

Use export_portable_test.py with the built demo and replay executable paths to check golden image bytes, invalid output destinations, same-path/hardlink protection, and symlink protection where supported. The three reviewed scripts also reproduce Linux file-size-limit failures; Windows does not use POSIX resource limits. Run the scripts using Python 3, not optimized (-O) mode.

InputTrace2D moves reset the source to a reusable empty trace; ReplaySession2D is intentionally noncopyable and nonmovable. Replay remains bounded to 36,000 ticks.
