# SKK dictionaries (not part of this repository)

The Japanese input method (`stdlib/ime.sp`) can load a big dictionary in SKK format from `/usr/share/skk/SKK-JISYO.L` on the data disk. The dictionary
is **not** included in this repository: SKK-JISYO.L (https://github.com/skk-dev/dict) is distributed under the GNU General Public License, version 2 or later,
while this repository is MIT licensed. It is only read as data at run time; it is not linked into or compiled into Sprint or SprintOS.

To use it: `SKK_DICT=/path/to/SKK-JISYO.L python3 tools/linux/build_firefox_disk.py FIREFOX_DIR OUT.img` (the file may be EUC-JP, as distributed, or UTF-8).
Whoever distributes a disk image that contains the dictionary must follow the GPL for that file (its header names the authors and the terms).
