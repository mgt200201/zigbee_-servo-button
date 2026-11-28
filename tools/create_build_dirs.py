import sys
from pathlib import Path


if __name__ == "__main__":
    for directory in sys.argv[1:]:
        Path(directory).mkdir(parents=True, exist_ok=True)
