#!/usr/bin/env python3
"""Regenerates every Madero prop / vehicle / pedestrian GLB and the shared textures, deterministically.  numpy + Pillow only.
   usage: python3 tools/madero/props/build_all.py [--no-validate] [--previews]"""
import os, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import atlas, street, bikes, nature, items, vehicles, people
from mlib import save
def main():
    atlas.build_all()
    for mod in (street, bikes, nature, items, vehicles):
        for m in mod.build(): save(m, m.name)
    people.build()
    if '--previews' in sys.argv: subprocess.check_call([sys.executable, os.path.join(HERE, 'preview.py')])
    if '--no-validate' not in sys.argv: subprocess.check_call([sys.executable, os.path.join(HERE, 'validate.py')])
if __name__ == '__main__': main()
