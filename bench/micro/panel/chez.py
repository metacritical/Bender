"""AI-authored Chez executable lookup shared by the warm and Stalin suites."""
import os
from pathlib import Path
import shutil


def executable():
    override = os.environ.get('CHEZ_BIN')
    names = (override,) if override else ('chez', 'chezscheme')
    for name in names:
        path = shutil.which(name)
        if path:
            return str(Path(path).absolute())
    raise FileNotFoundError(f'{" or ".join(names)} unavailable')
