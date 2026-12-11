#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# NSD3Recomp.sh: the program the Linux and macOS releases' players start
# (tools/release/make_release_linux.py, make_release_macos.py), as NSD3Recomp.exe
# (tools/release/launcher.c) is on Windows. On macOS, NSD3Recomp.command runs it in Terminal.
#
#   ./NSD3Recomp.sh --prepare --game=<PS4 game folder> [--update=<folder>] [--data=<folder>]
#   ./NSD3Recomp.sh --prepare --game=<extracted Switch game: exefs/ and romfs/, or a .nup> [--data=<folder>]
#       builds the game from the player's copy: runs tools/release.py with the release's Python,
#       its output passed through, and exits with its exit code (RecompLauncher's setup step).
#   ./NSD3Recomp.sh --setup [--game=<folder>] [--update=<folder>] [--data=<folder>]
#       the same, asking for the folders it is not given (a folder picker on a desktop, else a
#       question in the terminal) and showing its progress in a window. Without --game it reuses
#       the folders of the last setup when there was one.
#   ./NSD3Recomp.sh --prepare --server [--data=<folder>]
#       also builds the copy that hosts an online server (docs/HOSTING.md), once the game is
#       built (with --game, both).
#   ./NSD3Recomp.sh --host [--data=<folder>]
#       hosts an online server: builds it first if needed, asks for its name and passcode the
#       first time (kept in <data>/server-save), and runs it in this terminal until Ctrl-C.
#       Its output is in <data>/logs/server.log; the lines that matter are shown here.
#       (On macOS, "Host Server.command" runs this in Terminal.)
#   ./NSD3Recomp.sh --steam-shortcut [--data=<folder>] [--portrait=<image>] [--wide=<image>]
#                   [--hero=<image>] [--logo=<image>] [--icon=<image>] [--launch-options=<text>]
#       adds this program (or the AppImage it runs in) to Steam as a non-Steam game, with artwork
#       made from your copy or your own images (tools/steam_shortcut.py). Steam must be closed.
#   ./NSD3Recomp.sh [--data=<folder>] [arguments for the game]
#       plays: starts <data>/build/d3 with its folders set from <data> and its output in
#       <data>/logs/d3.log (the three before kept as d3-1.log to d3-3.log). When the game is not
#       built yet, or was built by another release, it runs --setup first. After a crash it
#       offers a filled-in GitHub bug report (tools/crash_report.py).
#
# <data> is --data, else RECOMPLAUNCHER_DATA (RecompLauncher's {data}), else recompdata beside
# this file. A D3_ setting already in the environment wins over the folder's.

here=$(cd "$(dirname "$0")" && pwd -P) || exit 1
python=$here/toolchain/python/bin/python3
script=$here/src/recomp/tools/release.py
title="Diablo III (NSD3Recomp)"
export PYTHONUTF8=1 PYTHONDONTWRITEBYTECODE=1

mode=play data= game= update= server= switch_copy= ps4_copy= ask=
for arg in "$@"; do
    case $arg in
        --prepare) mode=prepare ;;
        --setup) mode=setup ;;
        --host) mode=host ;;
        --steam-shortcut) mode=steam ;;
        --server) server=1 ;;
        --data=*) data=${arg#--data=} ;;
        --game=*) game=${arg#--game=} ;;
        --update=*) update=${arg#--update=} ;;
        --switch=*) switch_copy=${arg#--switch=} ;;   # RecompLauncher's games list: each copy
        --ps4=*) ps4_copy=${arg#--ps4=} ;;            # built into <data>/switch and <data>/ps4
    esac
done
# RecompLauncher fills in {data} in start.args but not in a game's own args (games[].args), so under
# its games list each game arrives with --data={data}/<kind>. The {data} is RECOMPLAUNCHER_DATA.
case $data in '{data}'*) data=${RECOMPLAUNCHER_DATA:-$here/recompdata}${data#'{data}'} ;; esac
[ -n "$data" ] || data=${RECOMPLAUNCHER_DATA:-$here/recompdata}
mkdir -p "$data" 2>/dev/null
data=$(cd "$data" && pwd -P) || exit 1
# A launcher too old for RecompLauncher's games list starts with <data> itself, which then holds
# no build but games.txt: the first copy built there is played.
if [ "$mode" = play ] && [ ! -e "$data/build/d3" ] && [ -f "$data/games.txt" ]; then
    kind=$(head -n 1 "$data/games.txt")
    case $kind in switch|ps4) data=$data/$kind ;; esac
fi

# --- talking to the player -------------------------------------------------------------------

# Windows come from zenity or kdialog where the desktop has one, else from Tk in the release's own
# Python (tools/release/dialog.py), so a desktop with neither still gets them.
dialog=$here/src/recomp/tools/release/dialog.py
has_tk() {
    [ -n "$DISPLAY" ] && [ -x "$python" ] && [ -f "$dialog" ] || return 1
    [ -n "$tk_ok" ] || { "$python" "$dialog" check >/dev/null 2>&1 && tk_ok=yes || tk_ok=no; }
    [ "$tk_ok" = yes ]
}
graphical() {
    [ -n "$DISPLAY$WAYLAND_DISPLAY" ] && { command -v zenity || command -v kdialog; } >/dev/null 2>&1 || has_tk
}
in_terminal() { [ -t 0 ] && [ -t 1 ]; }

# message info|error TEXT
message() {
    if in_terminal || ! graphical; then
        printf '\n%s\n' "$2" >&2
    elif command -v zenity >/dev/null 2>&1; then
        zenity --"$1" --title="$title" --no-wrap --text="$2" 2>/dev/null
    elif command -v kdialog >/dev/null 2>&1; then
        if [ "$1" = error ]; then kdialog --title "$title" --error "$2"; else kdialog --title "$title" --msgbox "$2"; fi 2>/dev/null
    else
        "$python" "$dialog" "$1" "$2" 2>/dev/null
    fi
}

# pick_folder QUESTION -> the folder on stdout; fails when cancelled
pick_folder() {
    if in_terminal || ! graphical; then
        in_terminal || return 1
        printf '\n%s\n> ' "$1" >&2
        IFS= read -r answer || return 1
        # A folder dragged into Terminal comes as /path/with\ spaces and a space after it.
        answer=$(printf '%s' "$answer" | sed 's/[[:space:]]*$//; s/\\\(.\)/\1/g')
        answer=$(printf '%s' "$answer" | sed "s/^[\"']//; s/[\"']$//; s/^~/$(printf '%s' "$HOME" | sed 's/[\/&]/\\&/g')/")
        [ -n "$answer" ] && printf '%s\n' "$answer"
    elif command -v zenity >/dev/null 2>&1; then
        zenity --file-selection --directory --title="$1" 2>/dev/null
    elif command -v kdialog >/dev/null 2>&1; then
        kdialog --title "$1" --getexistingdirectory "$HOME" 2>/dev/null
    else
        "$python" "$dialog" folder "$1" 2>/dev/null
    fi
}

# yes_no QUESTION -> succeeds for yes
yes_no() {
    if in_terminal || ! graphical; then
        printf '\n%s [y/N] ' "$1" >&2
        IFS= read -r answer && case $answer in [Yy]*) return 0 ;; esac
        return 1
    elif command -v zenity >/dev/null 2>&1; then
        zenity --question --title="$title" --no-wrap --text="$1" 2>/dev/null
    elif command -v kdialog >/dev/null 2>&1; then
        kdialog --title "$title" --yesno "$1" 2>/dev/null
    else
        "$python" "$dialog" question "$1" 2>/dev/null
    fi
}

# --- setting up ------------------------------------------------------------------------------

prepare() {
    if [ ! -x "$python" ]; then
        echo "This release's Python is missing (toolchain/python): download the release again." >&2
        return 1
    fi
    "$python" -u "$script" --prepare --data="$data" "$@"
}

# The folders the last setup used ("copy" in built.txt, base game first, the update last).
last_folders() {
    [ -f "$data/built.txt" ] || return 1
    "$python" - "$data/built.txt" <<'EOF'
import json, sys
copy = json.load(open(sys.argv[1]))["copy"]
print(copy[0])
print(copy[-1] if len(copy) > 1 else "")
EOF
}

# Whether the game was built by this release.
built() {
    [ -x "$data/build/d3" ] && [ -f "$data/built.txt" ] && [ -x "$python" ] || return 1
    "$python" - "$data/built.txt" "$here/release.txt" <<'EOF'
import json, sys
sys.exit(json.load(open(sys.argv[1]))["release"] != open(sys.argv[2]).read().strip())
EOF
}

# Not under RecompLauncher: the first archive the game folder's list (ps4game-files.txt,
# tools/ps4/ps4game.py) names that is no longer there. The game reads them from the player's
# copy (issue #132: no links), so a copy moved or deleted since setup is asked for again.
copy_moved() {
    [ -z "$RECOMPLAUNCHER_DATA" ] && [ -x "$python" ] || return 1
    list=${D3_GAME_DIR:-$data/work/game}/ps4game-files.txt
    [ -f "$list" ] || return 1
    "$python" - "$list" <<'EOF'
import os, re, sys
for line in open(sys.argv[1], encoding="utf-8"):
    if line.startswith("#") or "\t" not in line:
        continue
    src = line.rstrip("\r\n").split("\t", 1)[1]
    found = re.search(r"\.zar(?=[/\\])", src, re.IGNORECASE)   # an archive inside a .zar: the .zar
    src = src[:found.end()] if found else src
    if not os.path.exists(src):
        print(src)
        sys.exit(0)
sys.exit(1)
EOF
}

setup() {
    if [ -z "$game" ] && [ -z "$ask" ] && folders=$(last_folders); then
        game=$(printf '%s\n' "$folders" | sed -n 1p)
        update=$(printf '%s\n' "$folders" | sed -n 2p)
    fi
    if [ -z "$game" ]; then
        if ! in_terminal && ! graphical; then
            echo "Set up from a terminal: ./NSD3Recomp.sh --setup" >&2
            return 1
        fi
        message info "Diablo III is built on this computer from your own copy, at game version 2.7.7:
- PS4: your dumped game folder (CUSA00242, or the Brazilian CUSA00243 or European CUSA00433 / CUSA00434) and its update.
  It needs about 45 GB free here.
- Nintendo Switch: the folder you extracted your dump into with the 2.7.7 update
  applied, holding exefs/ and romfs/ (README.txt says how). About 2 GB free here.
  A .nup holding the game and its update works too, from a terminal (README.txt).

Next, choose your PS4 game folder (the one holding eboot.bin and CPKs) or your
Switch folder; for a PS4 copy, then its update folder." || true
        game=$(pick_folder "Your PS4 game folder (CUSA00242, CUSA00243, CUSA00433 or CUSA00434, holding eboot.bin and CPKs), or your extracted Switch game (holding exefs and romfs)") || return 1
        # No question for a Switch copy (its update is applied when it is extracted), or when the
        # update is already in the game folder, or beside it as <game>-patch or <game>-UPDATE
        # (tools/ps4/ps4pack.py's patch_beside).
        beside=
        [ -f "$game/exefs/main" ] && beside=1
        case $game in *.zar|*.ZAR) ;; *) [ -f "$game" ] && beside=1 ;; esac   # a .nup holds its update
        # A PS4 game kept as a .zar (as shadPS4 runs it; read in place): its update beside it is a
        # folder or a .zar too (CUSA00242-patch.zar, CUSA00242-UPDATE.zar). The setup step reads
        # the .zar to see whether the update is already in it.
        stem=${game%/}
        case $stem in *.zar|*.ZAR) stem=${stem%.*}; beside=1 ;; esac
        for s in -patch -PATCH -UPDATE -update _patch _update; do
            [ -d "$stem$s/Update/CPKs" ] && beside=1
            [ -f "$stem$s.zar" ] && beside=1
        done
        if [ ! -d "$game/Update/CPKs" ] && [ -z "$beside" ]; then
            update=$(pick_folder "Its update folder (game version 2.7.7)") || return 1
        fi
    fi
    set -- --game="$game"
    [ -n "$update" ] && set -- "$@" --update="$update"

    mkdir -p "$data/logs"
    log=$data/logs/setup.log
    status=$data/logs/.setup-status
    rm -f "$status"
    # The progress window, as zenity --progress takes it: percent lines and "# text" lines.
    to_progress() {
        awk '/^progress / { text = $0; sub(/^progress [^ ]* /, "", text)
                            printf "%d\n# %s\n", $2 * 100, text; fflush() }'
    }
    if ! in_terminal && [ -n "$DISPLAY$WAYLAND_DISPLAY" ] && command -v zenity >/dev/null 2>&1; then
        { prepare "$@"; echo $? >"$status"; } 2>&1 | tee "$log" | to_progress |
            zenity --progress --title="$title" --text="Setting up" --width=480 --percentage=0 --auto-close 2>/dev/null
    elif ! in_terminal && has_tk; then
        { prepare "$@"; echo $? >"$status"; } 2>&1 | tee "$log" | to_progress | "$python" "$dialog" progress "$title"
    else
        if ! in_terminal && [ -n "$DISPLAY$WAYLAND_DISPLAY" ]; then
            # No zenity for a progress window: show the setup in a terminal window instead.
            for term in konsole gnome-terminal xfce4-terminal xterm; do
                command -v "$term" >/dev/null 2>&1 || continue
                case $term in
                    gnome-terminal) "$term" --wait -- "$0" --setup --data="$data" "$@" ;;
                    xfce4-terminal) "$term" --disable-server -x "$0" --setup --data="$data" "$@" ;;
                    *) "$term" -e "$0" --setup --data="$data" "$@" ;;
                esac
                built
                return
            done
        fi
        { prepare "$@"; echo $? >"$status"; } 2>&1 | tee "$log"
    fi
    code=$(cat "$status" 2>/dev/null || echo 1)
    rm -f "$status"
    if [ "$code" != 0 ]; then
        message error "The setup stopped:

$(grep -v '^progress ' "$log" | tail -n 8)

Everything it printed is in $log." || true
        return 1
    fi
    if in_terminal; then
        echo
        echo "Ready to play: run ./NSD3Recomp.sh (or add it to Steam; see README.txt)."
        printf 'Press Enter to close. '
        read -r _ || true
    fi
    return 0
}

# --- playing ---------------------------------------------------------------------------------

default() {   # default NAME SUBFOLDER: sets NAME only when the player has not
    eval "[ -n \"\${$1}\" ]" || eval "export $1=\"\$data/$2\""
}

play() {
    exe=$data/build/d3
    missing=$(ldd "$exe" 2>/dev/null | sed -n 's/^[[:space:]]*\([^ ]*\) => not found.*/\1/p' | tr '\n' ' ')
    if [ -n "$missing" ]; then
        case $missing in *SDL2*) hint="SDL2: on Ubuntu or Debian, sudo apt install libsdl2-2.0-0; on Fedora, sudo dnf install SDL2; on Arch, sudo pacman -S sdl2." ;; esac
        message error "The game needs libraries this system does not have: $missing
${hint:-}" || true
        return 1
    fi
    default D3_GAME_DIR work/game
    default D3_SAVE_DIR saves
    default D3_SNO_DIR pack
    # A Switch build has no PS4 shaders: without the folder, the game uses the Switch's own.
    [ -d "$data/work/shaders" ] && default D3_PS4_SHADERS work/shaders
    default D3_SHADER_CACHE cache/shaders
    mkdir -p "$data/logs"
    for i in 3 2 1; do
        newer=$data/logs/d3-$((i - 1)).log
        [ "$i" = 1 ] && newer=$data/logs/d3.log
        [ -f "$newer" ] && mv -f "$newer" "$data/logs/d3-$i.log"
    done
    # The game's own arguments: everything but this script's.
    count=$#
    while [ "$count" -gt 0 ]; do
        case $1 in --data=*|--setup|--game=*|--update=*) ;; *) set -- "$@" "$1" ;; esac
        shift
        count=$((count - 1))
    done
    # Under RecompLauncher: the game folder's list of the archives' paths, written again from the
    # copy it passes, as the setup step wrote it (tools/ps4/ps4game.py --refresh), so a copy the
    # player moved and picked again is read from its new place.
    if [ -n "$RECOMPLAUNCHER_DATA" ] && [ -n "$game" ] && [ -x "$python" ]; then
        if ! "$python" "$here/src/recomp/tools/ps4/ps4game.py" --refresh --ps4 "$game" ${update:+--ps4 "$update"} \
            --out "$D3_GAME_DIR" >"$data/logs/d3.log" 2>&1; then
            message error "Could not read your game's archives from your copy: it was moved or deleted since setup, or is not the whole copy. $data/logs/d3.log says why. Put the copy back, or pick where it is now and run the setup again." || true
            return 1
        fi
    fi
    # A Switch build: the shaders the game met last time are translated now, so they draw.
    if [ -f "$data/build/switch.txt" ] && [ -x "$python" ]; then
        in_terminal && echo "Translating the shaders the game met last time (if any)."
        "$python" "$script" --shaders --data="$data" >>"$data/logs/d3.log" 2>&1
    fi
    cd "$data" || return 1
    in_terminal && echo "Playing. The game's output is in $data/logs/d3.log."
    "$exe" "$@" >>"$data/logs/d3.log" 2>&1
    code=$?
    # Not a clean end: tools/crash_report.py notes a silent one in the log and, after a crash,
    # asks whether to open a filled-in GitHub bug report. Nothing is sent from here.
    if [ "$code" != 0 ] && [ -x "$python" ]; then
        "$python" "$here/src/recomp/tools/crash_report.py" --log="$data/logs/d3.log" --code="$code" \
            --data="$data" --ask || true
    fi
    return "$code"
}

# --- hosting an online server (docs/HOSTING.md) --------------------------------------------

# ask QUESTION -> the answer on stdout (empty when there is no one to ask)
ask() {
    [ -t 0 ] && [ -t 2 ] || return 1    # (its own output is the answer, not the terminal)
    printf '%s ' "$1" >&2
    IFS= read -r answer || return 1
    printf '%s\n' "$answer"
}

host() {
    exe=$data/build-server/d3
    if [ ! -x "$exe" ] || [ ! -f "$data/built-server.txt" ]; then
        if ! built; then
            setup || return 1
        fi
        echo "Building the server (once; it takes about as long as the game's build)."
        prepare --server || { message error "The server could not be set up: the lines above say why." || true; return 1; }
    fi
    save=$data/server-save
    mkdir -p "$save"
    if [ ! -s "$save/server-name.txt" ]; then
        name=$(ask "The server's name, as players' lists show it [Diablo Server]:") || name=
        [ -n "$name" ] || name="Diablo Server"
        printf '%s\n' "$name" >"$save/server-name.txt"
    fi
    if [ ! -s "$save/passcode.txt" ]; then
        code=
        while [ -z "$code" ]; do
            code=$(ask "Choose a passcode players must type to join (a few words; share it only with them):") || {
                message error "Host from a terminal the first time, to choose the passcode: ./NSD3Recomp.sh --host" || true
                return 1
            }
        done
        (umask 077; printf '%s\n' "$code" >"$save/passcode.txt")
    fi
    D3_PLAYER_NAME=$(sed -n 1p "$save/server-name.txt")
    D3_SERVER_CODE=$(sed -n 1p "$save/passcode.txt")
    export D3_PLAYER_NAME D3_SERVER_CODE
    export D3_SERVER_NO_HERO=1 D3_SAVE_DIR="$save"
    [ -n "$D3_LDN_DATA_PORT" ] || export D3_LDN_DATA_PORT=41758
    default D3_GAME_DIR work/game
    default D3_SNO_DIR pack
    mkdir -p "$data/logs"
    log=$data/logs/server.log
    [ -f "$log" ] && mv -f "$log" "$data/logs/server-1.log"
    echo "Hosting '$D3_PLAYER_NAME'. The passcode and name are in $save (passcode.txt, server-name.txt):"
    echo "change them there, then start the server again. Ctrl-C stops it. Its full output: $log"
    echo
    cd "$data" || return 1
    # The server writes everything to the log and shows the lines that matter here itself
    # (D3_SERVER_LOG). Ctrl-C stops it, and it closes the router's ports first; this script
    # waits for it rather than stopping with it.
    trap ':' INT
    D3_SERVER_LOG=$log "$exe"
    trap - INT
    echo
    echo "The server stopped."
}

case $mode in
    prepare)
        set --
        [ -n "$game" ] && set -- "$@" --game="$game"
        [ -n "$update" ] && set -- "$@" --update="$update"
        [ -n "$switch_copy" ] && set -- "$@" --switch="$switch_copy"
        [ -n "$ps4_copy" ] && set -- "$@" --ps4="$ps4_copy"
        [ -n "$server" ] && set -- "$@" --server
        prepare "$@"
        ;;
    host)
        host
        ;;
    steam)
        # Only the tool's own options are passed on; the program it adds is the AppImage this
        # runs in, or this file.
        for arg in "$@"; do
            shift
            case $arg in
                --portrait=*|--wide=*|--hero=*|--logo=*|--icon=*|--launch-options=*|--steam=*|--user=*|--name=*)
                    set -- "$@" "$arg" ;;
            esac
        done
        said=$("$python" "$here/src/recomp/tools/steam_shortcut.py" --data="$data" \
            --exe="${APPIMAGE:-$here/NSD3Recomp.sh}" "$@" 2>&1)
        code=$?
        if [ "$code" = 0 ]; then message info "$said"; else message error "$said"; fi
        exit "$code"
        ;;
    setup)
        setup
        ;;
    play)
        if built && missing=$(copy_moved); then
            message info "Your game copy is no longer where it was set up from:
$missing is missing.

The game reads its archives from your copy, so it can't start without it. Choose where your
copy is now; your converted files are kept." || true
            ask=1 game= update=
            setup || exit 1
            built || exit 1
        fi
        if ! built; then
            setup || exit 1
            built || exit 1
            in_terminal || message info "Ready to play. Next time, start NSD3Recomp.sh to play.

To play from Steam (on the Steam Deck, in Gaming Mode), add NSD3Recomp.sh as a
non-Steam game: README.txt says how." || true
        fi
        play "$@"
        ;;
esac
