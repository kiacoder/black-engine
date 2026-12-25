"""Historical completion phase; no source changes without --apply."""
from upgrade_gi_live_fast import main


if __name__ == "__main__":
    raise SystemExit(main(finish_only=True))
