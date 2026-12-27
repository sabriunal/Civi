#!/bin/sh
# Extracts the strings of the files in POTFILES into civi.pot and merges them
# into *.po. Does the same as `meson compile civi-update-po`, without Meson.
set -e
cd "$(dirname "$0")/.."
xgettext --files-from=po/POTFILES --from-code=UTF-8 --keyword=_ --keyword=ngettext:1,2 --keyword=i18n \
    --add-comments=Translators --package-name=civi -o po/civi.pot
for lang in $(cat po/LINGUAS); do
    msgmerge --quiet --no-fuzzy-matching --update --backup=none "po/$lang.po" po/civi.pot
done
