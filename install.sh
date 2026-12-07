#!/bin/sh
# Builds Dot and Motion and puts it in your own OBS plugins folder (no root needed). Restart OBS afterwards.
# Flatpak OBS: run with OBS_PLUGINS=~/.var/app/com.obsproject.Studio/config/obs-studio/plugins
set -e
cd "$(dirname "$0")"
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build build
dest="${OBS_PLUGINS:-${XDG_CONFIG_HOME:-$HOME/.config}/obs-studio/plugins}"
cmake --install build --prefix "$dest" >/dev/null
echo "Installed to $dest/dot-and-motion"
echo "Restart OBS, then right-click a source or scene > Filters > + (under Effect Filters) > Dot Image, Motion Trail, Glow..."
