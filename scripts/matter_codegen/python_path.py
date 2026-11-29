from pathlib import Path
import sys


class PythonPath:
    def __init__(self, path, relative_to):
        self.path = str(Path(relative_to).resolve().parent / path)

    def __enter__(self):
        sys.path.insert(0, self.path)

    def __exit__(self, exc_type, exc_value, traceback):
        sys.path.remove(self.path)
