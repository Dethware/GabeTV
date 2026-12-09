# Build image for the music player on gabecube: the SteamOS toolchain (toolchains/steamos-3.10)
# plus mpv from SteamOS's own repositories, in the version built against the libraries the
# Steam Machine has (as apps/jellyfin-desktop's image).
#
#   docker build -t tv/apps/music:dev apps/music
FROM tv/toolchains/steamos-3.10:dev

# No -y: stay on the package lists the toolchain image was built from.
RUN pacman -S --noconfirm --needed mpv patchelf \
 && pacman -Scc --noconfirm \
 && pacman -Q > /etc/toolchain-packages.txt
