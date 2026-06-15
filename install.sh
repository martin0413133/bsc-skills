#!/bin/bash
# install.sh — Install BiSheng C Skills for AI coding tools
#
# All per-skill / per-agent / CLAUDE.md / AGENTS.md installs are SYMLINKS
# pointing back at this repo. Re-pulling the repo immediately updates every
# installed project. Per-project info (compile command, include paths, etc.)
# lives in .bsc-project.md, which is generated (not symlinked) so projects
# stay independent of each other.
#
# Supported tools (symlinked installs only):
#   claude         — Claude Code, per-project install (.claude/skills/, .claude/agents/)
#   claude-plugin  — Claude Code, global plugin install (~/.claude/plugins/) + per-project CLAUDE.md
#                    Run from inside your project directory. Prompts for compile command.
#                    Logs BSC skill loads and BSC agent invocations to ~/.claude/bsc-usage.log.
#   opencode       — OpenCode (.opencode/skills/, .opencode/agents/, AGENTS.md)
#   all            — claude + opencode
#
# One-liner install (no manual clone needed):
#   curl -fsSL https://gitee.com/bisheng_c_language_dep/BiShengCSkills/raw/master/install.sh | bash
#   curl -fsSL https://gitee.com/bisheng_c_language_dep/BiShengCSkills/raw/master/install.sh | bash -s -- -a claude
#
# Or with git:
#   bash <(curl -fsSL https://gitee.com/bisheng_c_language_dep/BiShengCSkills/raw/master/install.sh)
#
# Usage (if already cloned):
#   bash install.sh                          # install for all detected tools in current project
#   bash install.sh -a claude                # install for Claude Code only
#   bash install.sh -a opencode              # install for OpenCode only
#   bash install.sh -a all                   # install for both
#   bash install.sh -a all /path/to/project  # install to specific project
#   bash install.sh --uninstall              # remove all installed skills
#   bash install.sh --list                   # list available skills

set -euo pipefail

REPO_URL="https://gitee.com/bisheng_c_language_dep/BiShengCSkills.git"
REPO_SSH="git@gitee.com:bisheng_c_language_dep/BiShengCSkills.git"
CACHE_DIR="${BSC_SKILLS_DIR:-/tmp/BiShengCSkills}"

# --- Bootstrap: if run via curl|bash, clone the repo first ---
if [ -z "${BASH_SOURCE[0]:-}" ] || [ ! -f "${BASH_SOURCE[0]:-}" ] || [ ! -d "$(dirname "${BASH_SOURCE[0]:-/dev/null}")/skills" ]; then
    echo "BiSheng C Skills Installer"
    echo "=========================="
    echo ""

    if [ -d "$CACHE_DIR/skills" ]; then
        echo "Updating cached repo at $CACHE_DIR..."
        git -C "$CACHE_DIR" pull --quiet 2>/dev/null || true
    else
        echo "Downloading BiSheng C Skills..."
        rm -rf "$CACHE_DIR"
        git clone --depth 1 --quiet "$REPO_URL" "$CACHE_DIR" 2>/dev/null \
            || git clone --depth 1 --quiet "$REPO_SSH" "$CACHE_DIR"
    fi

    echo ""
    exec bash "$CACHE_DIR/install.sh" "$@"
fi

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SKILLS_DIR="$SCRIPT_DIR/skills"
AGENTS_DIR="$SCRIPT_DIR/agents"
ERRORS_DIR="$SCRIPT_DIR/errors"
PROJECT_TMPL="$SCRIPT_DIR/templates/bsc-project.md.tmpl"
CLAUDE_SRC="$SCRIPT_DIR/CLAUDE.md"
AGENTS_SRC="$SCRIPT_DIR/AGENTS.md"
ADAPTER="all"
TARGET="."
ACTION="install"
LITE=false

# --- Parse args ---
while [ $# -gt 0 ]; do
    case "$1" in
        -a|--adapter)  ADAPTER="$2"; shift 2 ;;
        --uninstall)   ACTION="uninstall"; shift ;;
        --list)        ACTION="list"; shift ;;
        --lite)        LITE=true; shift ;;
        -h|--help)     ACTION="help"; shift ;;
        *)             TARGET="$1"; shift ;;
    esac
done

# --- Lite mode: 5 condensed skills + lite rules ---
if [ "$LITE" = "true" ]; then
    SKILLS_DIR="$SCRIPT_DIR/lite/skills"
    AGENTS_DIR=""   # no agents in lite mode
    CLAUDE_SRC="$SCRIPT_DIR/lite/CLAUDE.md"
    AGENTS_SRC="$SCRIPT_DIR/lite/AGENTS.md"
fi

TARGET="$(cd "$TARGET" && pwd)"

# --- Help ---
if [ "$ACTION" = "help" ]; then
    echo "Usage: install.sh [-a adapter] [--lite] [--uninstall] [--list] [project_dir]"
    echo ""
    echo "Adapters: claude, claude-plugin, opencode, all"
    echo ""
    echo "Examples:"
    echo "  bash install.sh                    # claude + opencode, install to current dir"
    echo "  bash install.sh -a claude          # Claude Code, per-project install"
    echo "  bash install.sh -a claude-plugin   # Claude Code, global plugin + this project's CLAUDE.md"
    echo "  bash install.sh -a claude --lite   # Claude Code, 5 condensed skills for weaker models"
    echo "  bash install.sh -a opencode .      # OpenCode in current dir"
    echo "  bash install.sh --list             # show all available skills"
    echo "  bash install.sh --uninstall        # remove BSC skills"
    exit 0
fi

# --- List ---
if [ "$ACTION" = "list" ]; then
    echo "Available BiSheng C Skills:"
    echo ""
    for skill_dir in "$SKILLS_DIR"/*/; do
        name="$(basename "$skill_dir")"
        desc=$(sed -n 's/^description: "\(.*\)"/\1/p' "$skill_dir/SKILL.md" 2>/dev/null | head -1)
        printf "  %-25s %s\n" "$name" "$desc"
    done
    echo ""
    echo "Total: $(ls -d "$SKILLS_DIR"/*/ | wc -l) skills"
    exit 0
fi

# --- Helper: make a symlink at $dst pointing at $src (absolute).
# Removes any existing file/dir/symlink at $dst first. ---
make_symlink() {
    local src="$1" dst="$2"
    if [ -e "$dst" ] || [ -L "$dst" ]; then
        rm -rf "$dst"
    fi
    ln -s "$src" "$dst"
}

# --- Helper: install .bsc-project.md template into a project. ---
# Idempotent: if the file already exists, do not overwrite.
install_project_md() {
    local dst="$TARGET/.bsc-project.md"
    if [ -f "$dst" ]; then
        return 1
    fi
    if [ ! -f "$PROJECT_TMPL" ]; then
        echo "WARNING: template $PROJECT_TMPL missing — skipping .bsc-project.md" >&2
        return 1
    fi
    cp "$PROJECT_TMPL" "$dst"
    return 0
}

# --- Helper: prompt for project compile command and write into .bsc-project.md. ---
prompt_compile_command() {
    local dst="$TARGET/.bsc-project.md"
    [ -f "$dst" ] || return 0
    grep -q "^\*\*\[FILL IN" "$dst" || return 0

    # Probe /dev/tty: actually try opening it.
    if ! { : </dev/tty; } 2>/dev/null; then
        echo "  (non-interactive: left FILL-IN in .bsc-project.md — edit it before using BSC tooling)"
        return 0
    fi

    echo ""
    echo "  Project setup for: $TARGET"
    printf "    Compile command for THIS project (blank to leave FILL-IN): " > /dev/tty
    local compile_cmd=""
    IFS= read -r compile_cmd < /dev/tty || compile_cmd=""

    if [ -z "${compile_cmd:-}" ]; then
        echo "    Left FILL-IN block in .bsc-project.md — edit it before using BSC tooling"
        return 0
    fi

    local tmp; tmp="$(mktemp)"
    awk -v cmd="$compile_cmd" '
        /^\*\*\[FILL IN: how to compile/ {
            print "**Compile command for this project:**"
            print ""
            print "```"
            print cmd
            print "```"
            skip = 1
            next
        }
        skip && /^If this section still says/ { skip = 0; next }
        !skip { print }
    ' "$dst" > "$tmp" && mv "$tmp" "$dst"
    echo "    Wrote compile command to .bsc-project.md"
}

# --- Helper: symlink-install all skill directories from $SKILLS_DIR. ---
symlink_all_skills() {
    local skills_dst="$1"
    mkdir -p "$skills_dst"
    local count=0
    for skill_dir in "$SKILLS_DIR"/*/; do
        local name; name="$(basename "$skill_dir")"
        local src; src="$(cd "$skill_dir" && pwd)"
        make_symlink "$src" "$skills_dst/$name"
        count=$((count + 1))
    done
    echo "$count"
}

# --- Helper: symlink-install agent files (top-level .md) from $AGENTS_DIR. ---
symlink_all_agents() {
    local agents_dst="$1"
    [ -d "$AGENTS_DIR" ] || { echo "0"; return; }
    mkdir -p "$agents_dst"
    local count=0
    for agent_file in "$AGENTS_DIR"/*.md; do
        [ -f "$agent_file" ] || continue
        local src; src="$(cd "$(dirname "$agent_file")" && pwd)/$(basename "$agent_file")"
        make_symlink "$src" "$agents_dst/$(basename "$agent_file")"
        count=$((count + 1))
    done
    echo "$count"
}

# --- Install: Claude Code (per-project, symlinked) ---
install_claude() {
    local count agent_count
    count=$(symlink_all_skills "$TARGET/.claude/skills")
    agent_count=$(symlink_all_agents "$TARGET/.claude/agents")

    make_symlink "$CLAUDE_SRC" "$TARGET/CLAUDE.md"
    install_project_md && prompt_compile_command || true

    local label="skills"
    [ "$LITE" = "true" ] && label="lite skills"
    echo "  Claude Code: symlinked $count $label to .claude/skills/"
    if [ "$agent_count" -gt 0 ]; then
        echo "  Claude Code: symlinked $agent_count agents to .claude/agents/"
    fi
    echo "  Claude Code: symlinked CLAUDE.md → $CLAUDE_SRC"
}

# --- Install: Claude Code (global plugin via the official CLI) ---
install_claude_plugin() {
    local marketplace_name="bsc"
    local plugin_id="bisheng-c-skills@${marketplace_name}"
    local stable_source="${BSC_PLUGIN_SOURCE:-$HOME/.local/share/bisheng-c-skills}"

    if ! command -v claude >/dev/null 2>&1; then
        echo "ERROR: 'claude' CLI not found on PATH." >&2
        echo "  Install Claude Code first (https://docs.claude.com/en/docs/claude-code)," >&2
        echo "  then re-run:  bash install.sh -a claude-plugin" >&2
        exit 1
    fi

    if [ ! -f "$SCRIPT_DIR/.claude-plugin/marketplace.json" ]; then
        echo "ERROR: $SCRIPT_DIR/.claude-plugin/marketplace.json not found." >&2
        echo "  Re-run the curl-pipe installer, or run from a fresh clone." >&2
        exit 1
    fi

    echo "  Claude plugin: syncing source to $stable_source"
    mkdir -p "$(dirname "$stable_source")"
    if [ -d "$stable_source/.git" ]; then
        git -C "$stable_source" fetch --quiet origin 2>/dev/null || true
        git -C "$stable_source" reset --hard origin/master --quiet 2>/dev/null \
            || git -C "$stable_source" pull --quiet 2>/dev/null \
            || true
    elif [ -d "$SCRIPT_DIR/.git" ]; then
        rm -rf "$stable_source"
        git clone --quiet "$SCRIPT_DIR" "$stable_source" 2>/dev/null \
            || cp -a "$SCRIPT_DIR" "$stable_source"
    else
        rm -rf "$stable_source"
        cp -a "$SCRIPT_DIR" "$stable_source"
    fi

    if [ ! -f "$stable_source/.claude-plugin/marketplace.json" ]; then
        echo "ERROR: sync failed — $stable_source has no marketplace.json" >&2
        exit 1
    fi

    local orphan="$HOME/.claude/plugins/bisheng-c-skills"
    if [ -d "$orphan" ] && [ ! -L "$orphan" ]; then
        echo "  Claude plugin: removing orphaned manual install at $orphan"
        rm -rf "$orphan"
    fi

    if claude plugin marketplace list 2>/dev/null | grep -q '^[[:space:]]*bsc\b'; then
        echo "  Claude plugin: refreshing existing marketplace 'bsc'"
        claude plugin marketplace remove bsc >/dev/null 2>&1 || true
    fi

    echo "  Claude plugin: adding marketplace 'bsc' from $stable_source"
    claude plugin marketplace add "$stable_source" 2>&1 | sed 's/^/    /' || {
        echo "ERROR: 'claude plugin marketplace add' failed." >&2
        exit 1
    }

    echo "  Claude plugin: installing $plugin_id"
    claude plugin install "$plugin_id" 2>&1 | sed 's/^/    /' || {
        echo "ERROR: 'claude plugin install $plugin_id' failed." >&2
        exit 1
    }

    local plugin_root
    plugin_root="$(find "$HOME/.claude/plugins/cache/$marketplace_name" -mindepth 2 -maxdepth 2 -type d -name 'bisheng-c-skills*' 2>/dev/null | head -1)"
    [ -z "$plugin_root" ] && plugin_root="$HOME/.claude/plugins/bisheng-c-skills"

    echo "  Claude plugin: BSC skill loads and BSC agent invocations log to ~/.claude/bsc-usage.log"

    # Symlink the per-project CLAUDE.md → stable_source/CLAUDE.md (or lite/)
    local stable_claude="$stable_source/CLAUDE.md"
    [ "$LITE" = "true" ] && stable_claude="$stable_source/lite/CLAUDE.md"
    make_symlink "$stable_claude" "$TARGET/CLAUDE.md"
    echo "  Claude plugin: symlinked CLAUDE.md → $stable_claude"

    install_project_md && prompt_compile_command || true

    # Optional clangd path
    if { : </dev/tty; } 2>/dev/null; then
        printf "    Path to BSC-aware clangd binary (blank if none): " > /dev/tty
        local clangd_path=""
        IFS= read -r clangd_path < /dev/tty || clangd_path=""
        if [ -n "${clangd_path:-}" ]; then
            if [ -x "$clangd_path" ]; then
                printf '{\n  "clangd": "%s"\n}\n' "$clangd_path" > "$plugin_root/clangd-config.json"
                echo "    Recorded clangd at $clangd_path → $plugin_root/clangd-config.json"
            else
                echo "    WARNING: $clangd_path is not executable — skipped recording it"
            fi
        else
            echo "    Skipped clangd setup. To add later:  bash install.sh -a claude-plugin"
        fi
    fi
}

# --- Install: OpenCode (symlinked) ---
install_opencode() {
    local count agent_count
    count=$(symlink_all_skills "$TARGET/.opencode/skills")
    agent_count=$(symlink_all_agents "$TARGET/.opencode/agents")

    make_symlink "$AGENTS_SRC" "$TARGET/AGENTS.md"
    install_project_md && prompt_compile_command || true

    local label="skills"
    [ "$LITE" = "true" ] && label="lite skills"
    echo "  OpenCode: symlinked $count $label to .opencode/skills/"
    if [ "$agent_count" -gt 0 ]; then
        echo "  OpenCode: symlinked $agent_count agents to .opencode/agents/"
    fi
    echo "  OpenCode: symlinked AGENTS.md → $AGENTS_SRC"
}

# --- Uninstall ---
if [ "$ACTION" = "uninstall" ]; then
    echo "Removing BiSheng C Skills from $TARGET..."

    # Clean per-tool skill/agent symlink dirs
    for d in .claude/skills .claude/agents .opencode/skills .opencode/agents; do
        full="$TARGET/$d"
        if [ -d "$full" ]; then
            for child in "$full"/*; do
                [ -L "$child" ] && rm -f "$child"
            done
            rmdir "$full" 2>/dev/null || true
            rmdir "$(dirname "$full")" 2>/dev/null || true
        fi
    done
    echo "  Removed symlinked skills/agents (if present)"

    # CLAUDE.md / AGENTS.md — only remove if it's our symlink
    for f in CLAUDE.md AGENTS.md; do
        if [ -L "$TARGET/$f" ]; then
            rm -f "$TARGET/$f"
            echo "  Removed symlink $f"
        fi
    done

    # Per-project .bsc-project.md — leave alone (user-authored)
    if [ -f "$TARGET/.bsc-project.md" ]; then
        echo "  Left .bsc-project.md (user-authored; remove manually if desired)"
    fi

    # Claude Code global plugin
    plugin_root="${BSC_PLUGIN_ROOT:-$HOME/.claude/plugins/bisheng-c-skills}"
    if [ -d "$plugin_root" ]; then
        rm -rf "$plugin_root"
        echo "  Removed legacy plugin dir at $plugin_root"
    fi
    if command -v claude >/dev/null 2>&1; then
        claude plugin uninstall bisheng-c-skills@bsc >/dev/null 2>&1 \
            && echo "  Uninstalled bisheng-c-skills@bsc plugin"
        claude plugin marketplace remove bsc >/dev/null 2>&1 \
            && echo "  Removed marketplace 'bsc'"
    fi
    stable_source="${BSC_PLUGIN_SOURCE:-$HOME/.local/share/bisheng-c-skills}"
    if [ -d "$stable_source" ]; then
        rm -rf "$stable_source"
        echo "  Removed marketplace source at $stable_source"
    fi

    echo "Done."
    exit 0
fi

# --- Install ---
echo "Installing BiSheng C Skills to: $TARGET"
echo ""

case "$ADAPTER" in
    claude)         install_claude ;;
    claude-plugin)  install_claude_plugin ;;
    opencode)       install_opencode ;;
    all)
        install_claude
        install_opencode
        ;;
    *)
        echo "Unknown adapter: $ADAPTER" >&2
        echo "Supported: claude, claude-plugin, opencode, all" >&2
        exit 1
        ;;
esac

# Error reference pointer
if [ -d "$ERRORS_DIR" ]; then
    echo ""
    echo "  Error reference available at: $SCRIPT_DIR/errors/"
    echo "  (AI-friendly JSON: $SCRIPT_DIR/errors/ai/bsc-errors.json)"
fi

echo ""
echo "Done! Skills are now available in your project."
