import os
import re
import shutil

root = '/Volumes/miDrive/AllBooks'
paper_dirs = ('All Papers', 'Research_Papers', 'New Research Paper iDea', 'BuddhistPapers', 'arXiv-', 'NeuralNet-Compression')
paper_name = re.compile(r'(?i)(\b\d{4}\.\d{4,5}(?:v\d+)?\b|\b10\.\d{4,9}[@_-]|(?:^|[ _-])(?:paper|research|thesis|whitepaper)(?:[ _.-]|$))')
for category in ('Bills', 'Travel', 'Finance', 'Career', 'Legal'):
    old = os.path.join('/Volumes/miDrive', category)
    new = os.path.join(root, category)
    if os.path.isdir(old):
        if os.path.exists(new):
            raise RuntimeError('Destination exists: ' + new)
        shutil.move(old, new)

moved = {'Books': 0, 'Research Papers': 0}
for source_top in ('Development', 'Downloads', 'New Downloads'):
    source_root = os.path.join(root, source_top)
    if not os.path.isdir(source_root):
        continue
    paths = []
    for directory, _, files in os.walk(source_root):
        paths.extend(os.path.join(directory, f) for f in files)
    for source in paths:
        rel = os.path.relpath(source, root)
        parts = rel.split(os.sep)
        category = 'Research Papers' if (any(any(marker in p for marker in paper_dirs) for p in parts[:-1]) or paper_name.search(parts[-1])) else 'Books'
        target = os.path.join(root, category, rel)
        os.makedirs(os.path.dirname(target), exist_ok=True)
        if os.path.lexists(target):
            raise RuntimeError('Collision: ' + target)
        shutil.move(source, target)
        moved[category] += 1
    for directory, dirs, files in os.walk(source_root, topdown=False):
        if not dirs and not files:
            os.rmdir(directory)
print(moved)
