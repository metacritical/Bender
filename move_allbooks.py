import os
import re
import shutil

ROOT = '/Volumes/miDrive'
DEST = os.path.join(ROOT, 'AllBooks')
PAPER_DIRS = {'All Papers', 'Research_Papers', 'New Research Paper iDea', 'BuddhistPapers', 'arXiv-2402.04825v3', 'NeuralNet-Compression', 'Epigraphica Indica'}
BOOK_DIRS = {'5 Dysfunctions of a team.', 'Childrens Books', 'Immigrate to Canada -  The Ultimate Playbook Collection - 8 Dec 2020', 'Science Journey', 'bhavishya-puran'}
EXCLUDE = re.compile(r'(?i)(invoice|receipt|bill|ticket|resume|coverletter|statement|passport|visa|certificate|agreement|license|licence|payment|tax|bank|insurance|presentation|pitch.deck|diagram|figure|template|sample|manual|guide_to_apply)')
PAPER = re.compile(r'(?i)(?:^|[/ _-])(?:arxiv|paper|research|thesis|whitepaper|proceedings)(?:$|[/ _.-])|\b\d{4}\.\d{4,5}(?:v\d+)?\b|\b10\.\d{4,9}[@_-]')
BOOK = re.compile(r'(?i)(z.library|libgen|springer|oreilly|o.reilly|packt|ebook|e.book|textbook|encyclop|volume|vol\.?\s*\d|978\d{9,}|isbn|ray tracing in a weekend)')

categories = {
    'Bills': re.compile(r'(?i)(bill|invoice|receipt|payment|transaction|statement|electricity|utility)'),
    'Travel': re.compile(r'(?i)(ticket|eticket|boarding|itinerary|passport|visa|flight)'),
    'Finance': re.compile(r'(?i)(tax|bank|insurance|loan|credit|financial|account)'),
    'Career': re.compile(r'(?i)(resume|coverletter|candidate|employment|offer.letter)'),
    'Legal': re.compile(r'(?i)(agreement|contract|license|licence|certificate|affidavit)'),
}
selected = []
for directory, dirs, files in os.walk(ROOT):
    if directory == ROOT:
        dirs[:] = [d for d in dirs if d not in ('Books', 'AllBooks', *categories) and not d.startswith('.')]
    else:
        dirs[:] = [d for d in dirs if not d.startswith('.') and d not in ('node_modules', '.git')]
    for name in files:
        lower = name.lower()
        if not lower.endswith(('.pdf', '.epub')):
            continue
        src = os.path.join(directory, name)
        rel = os.path.relpath(src, ROOT)
        parts = rel.split(os.sep)
        if parts[0] in ('Anton-Data', 'Desktop', 'Development', 'ML_Archives_2025'):
            if lower.endswith('.epub') or (parts[0] == 'Development' and name == 'Ray Tracing in a Weekend.pdf'):
                pass
            else:
                continue
        category = None
        if lower.endswith('.epub') or any(p in PAPER_DIRS | BOOK_DIRS for p in parts[:-1]) or (not EXCLUDE.search(rel) and (PAPER.search(name) or BOOK.search(name))):
            category = 'AllBooks'
        elif parts[0] in ('Downloads', 'New Downloads'):
            for label, pattern in categories.items():
                if pattern.search(rel):
                    category = label
                    break
        if category:
            selected.append((src, os.path.join(ROOT, category, rel)))

from collections import Counter
print('Selected:', len(selected), Counter(os.path.relpath(dst, ROOT).split(os.sep)[0] for _, dst in selected), flush=True)
moved = 0
for src, target in selected:
    os.makedirs(os.path.dirname(target), exist_ok=True)
    if os.path.lexists(target):
        print('COLLISION', target, flush=True)
        continue
    shutil.move(src, target)
    moved += 1
print('Moved:', moved, flush=True)
