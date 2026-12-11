# Root repo tooling for mirror-faces.
#
# Faces and tick-headers live in this repo as git subtrees (no submodules), and
# can be updated from their upstream repos.

faces         := "analog digital horizon radar slides words"
branch        := "main"
template_url  := "https://github.com/CoderElectronics/tick-app-template.git"
headers_url   := "https://github.com/CoderElectronics/tick-headers.git"
# where the original per-face repos are moved during migrate (kept as a backup)
backup        := "../mirror-faces-src"

default:
    @just --list

# ONE-TIME: convert faces to subtrees (keeps history), add upstream remotes, share tick-headers
migrate:
    #!/usr/bin/env bash
    set -euo pipefail
    cd "{{justfile_directory()}}"
    backup="{{backup}}"

    [ ! -e "$backup" ] || { echo "error: $backup already exists. Move it away or run 'just' with a different backup path." >&2; exit 1; }
    [ -z "$(git status --porcelain --ignore-submodules=all)" ] || { echo "error: root repo has uncommitted changes. Commit or stash them first." >&2; exit 1; }

    # preflight: every face must be a repo, with no untracked files that the import would miss
    for f in {{faces}}; do
      [ -e "$f/.git" ] || { echo "error: $f is not a git repo (already migrated?)" >&2; exit 1; }
      [ -z "$(git -C "$f" ls-files --others --exclude-standard)" ] || { echo "error: $f has untracked files. Commit or remove them first." >&2; exit 1; }
    done

    # 1. move the original repos aside and drop their gitlinks from the root index
    mkdir -p "$backup"
    for f in {{faces}}; do
      fb=$(git -C "$f" branch --show-current)
      echo "$fb" > "$backup/$f.branch"
      mv "$f" "$backup/$f"
      git rm -q --cached "$f"
    done
    git commit -q -m "Remove face gitlinks before subtree import"

    # 2. upstream remotes
    git remote get-url template >/dev/null 2>&1 || git remote add template "{{template_url}}"
    git remote get-url tick-headers >/dev/null 2>&1 || git remote add tick-headers "{{headers_url}}"
    git fetch -q template
    git fetch -q tick-headers

    # 3. import each face with history
    for f in {{faces}}; do
      echo "== importing $f"
      git subtree add --prefix="$f" "$backup/$f" "$(cat "$backup/$f.branch")" -m "Import $f with history"

      # drop the embedded tick-headers submodule; a shared copy is symlinked in below
      git rm -q --cached --ignore-unmatch "$f/tick-headers"
      git rm -q -f --ignore-unmatch "$f/.gitmodules"
      rm -rf "$f/tick-headers"
      git diff --cached --quiet || git commit -q -m "Drop tick-headers submodule from $f"

      # carry over uncommitted tracked changes from the original repo
      git -C "$backup/$f" diff HEAD --binary --ignore-submodules=all > "$backup/$f.patch"
      if [ -s "$backup/$f.patch" ]; then
        git apply --index --directory="$f" "$backup/$f.patch"
        git commit -q -m "Import uncommitted work in $f"
      fi
    done

    # 4. one shared tick-headers, symlinked into every face
    git subtree add --prefix=tick-headers tick-headers "{{branch}}" --squash -m "Add tick-headers"
    for f in {{faces}}; do
      ln -s ../tick-headers "$f/tick-headers"
      git add "$f/tick-headers"
    done
    git commit -q -m "Link shared tick-headers into faces"

    echo
    echo "Done. Originals are kept in $backup. Check history with: git log --oneline -- analog"

# Pull the latest tick-headers into the shared copy (affects every face).
pull-headers:
    git subtree pull --prefix=tick-headers tick-headers {{branch}} --squash -m "Update tick-headers"

# Pull tick-app-template changes into one face, e.g. `just pull-template analog`.
pull-template face:
    git subtree pull --prefix={{face}} template {{branch}} -m "Merge tick-app-template into {{face}}"

# Pull tick-app-template changes into every face (stops at the first conflict).
pull-templates:
    #!/usr/bin/env bash
    set -euo pipefail
    cd "{{justfile_directory()}}"
    for f in {{faces}}; do
      echo "== $f"
      just pull-template "$f"
    done

# Build one face, e.g. `just build analog`.
build face:
    cd {{face}} && just build

# Build every face.
build-all:
    #!/usr/bin/env bash
    set -euo pipefail
    cd "{{justfile_directory()}}"
    for f in {{faces}}; do
      echo "== $f"
      just build "$f"
    done
