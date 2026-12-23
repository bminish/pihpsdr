#!/usr/bin/env python3
"""Convert a props file's diversity modes to upstream TEST's numbering, once.

Upstream TEST 770d2824 put DIV_WDSP_FLOOR and DIV_WDSP_NNR at 1 and 2, so the
diversity modes Sum, Null and Best moved from 1, 2, 3 to 3, 4, 5. A props file
saved by a build from before that holds the old numbers, in
`diversity_auto_mode` and in every `diversity_group[N].mode`. devtest/everything
works with the new numbers, so an old file is converted once:

    tools/props_div_mode_renumber.py FILE.props [--dry-run] [--old]

Old 1, 2, 3 become 3, 4, 5; 0 (Manual) stays. A copy is kept first as
FILE.props.bak-divmode. Old and new can't always be told apart:
- a 4 or a 5 means the file is new already: nothing is done;
- a 2 means it is old (old Null; the new menu has no row at 2);
- otherwise 1 (old Sum or new WDSP, LC-086) and 3 (old Best or new Sum)
  can't be told apart: give --old to convert.
The canonical copy in ../bin-pihpsdr is read by builds with the old numbers:
convert a copy of it, never the file itself.
"""
import re
import shutil
import sys

KEY = re.compile(r'^(diversity_auto_mode|diversity_group\[\d+\]\.mode)=(-?\d+)\s*$')
OLD_TO_NEW = {0: 0, 1: 3, 2: 4, 3: 5}


def main(argv):
    args = [a for a in argv[1:] if not a.startswith('--')]
    dry = '--dry-run' in argv
    force_old = '--old' in argv

    if len(args) != 1:
        print(__doc__)
        return 2

    path = args[0]
    lines = open(path).read().split('\n')
    hits = [(i, m.group(1), int(m.group(2))) for i, l in enumerate(lines) for m in [KEY.match(l)] if m]

    if not hits:
        print(f'{path}: no diversity mode keys, nothing to do')
        return 0

    values = {v for _, _, v in hits}

    if values & {4, 5}:
        print(f'{path}: already in the new numbering (holds {sorted(values)}), nothing done')
        return 0

    if not values <= set(OLD_TO_NEW):
        print(f'{path}: unexpected values {sorted(values)}, nothing done')
        return 1

    if 2 not in values and not force_old:
        if values <= {0}:
            print(f'{path}: every mode is Manual (0), the same in both numberings: nothing to do')
            return 0

        print(f'{path}: only {sorted(values)} - 1 is old Sum or new WDSP, 3 old Best or new Sum; give --old if this file is old')
        return 1

    for i, key, v in hits:
        nv = OLD_TO_NEW[v]

        if nv != v:
            print(f'  {key}: {v} -> {nv}')
            lines[i] = f'{key}={nv}'

    if dry:
        print(f'{path}: dry run, not written')
        return 0

    shutil.copy2(path, path + '.bak-divmode')
    open(path, 'w').write('\n'.join(lines))
    print(f'{path}: converted; the old file is {path}.bak-divmode')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
