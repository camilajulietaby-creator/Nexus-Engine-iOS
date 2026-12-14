#!/usr/bin/env python3
"""Regenerates every Puerto Madero architecture asset deterministically (numpy + Pillow only).
   python3 tools/madero/arch/build_all.py [--no-previews]
Writes assets/textures/madero/arch_*.{jpg,png}, assets/models/madero/arch_*.glb and tools/madero/arch/previews/*.png."""
import sys, os, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import textures, galpon, torre, puente, naves, grua, pasarela


def main():
    t0 = time.time()
    textures.build_textures()
    sizes = {}
    for mod in (galpon, torre, puente, naves, grua, pasarela):
        sizes.update(mod.build_all())
    for p, s in sorted(sizes.items()):
        print('%-60s %8.1f KB' % (os.path.relpath(p), s / 1024))
    if '--no-previews' not in sys.argv:
        import preview
        preview.make_previews()
    print('done in %.1fs' % (time.time() - t0))


if __name__ == '__main__':
    main()
